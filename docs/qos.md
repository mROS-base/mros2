# QoS in mros2

From v0.6.0, `create_publisher()` and `create_subscription()` take a
`mros2::QoSProfile`, and embeddedRTPS matches endpoints by their QoS as DDS
does. This guide shows how to choose a profile and what changes when you
upgrade from v0.5.x.

- [Quick start](#quick-start)
- [Upgrading from v0.5.x](#upgrading-from-v05x)
- [Supported policies](#supported-policies)
- [Matching rules](#matching-rules)
- [Large messages](#large-messages)
- [Shutdown](#shutdown)

## Quick start

```cpp
#include "mros2.h"  // includes mros2/qos.h
#include "std_msgs/msg/string.hpp"

mros2::Node node = mros2::Node::create_node("mros2_node");

// Reliable, volatile, keep last 10: the same as rclcpp's create_publisher(topic, 10).
mros2::Publisher pub =
    node.create_publisher<std_msgs::msg::String>("to_linux", mros2::QoSProfile(10));

// Best Effort: matches Best Effort and Reliable publishers.
mros2::Subscriber sub = node.create_subscription<std_msgs::msg::String>(
    "to_stm", mros2::QoSProfile::best_effort(), callback);

// Or set each policy.
mros2::QoSProfile qos = mros2::QoSProfile::reliable();
qos.durability = rtps::DurabilityKind_t::TRANSIENT_LOCAL;
qos.depth = 5;
qos.deadline = mros2::Duration::from_ms(100);
mros2::Publisher status = node.create_publisher<std_msgs::msg::String>("status", qos);
```

Predefined profiles:

| profile | reliability | durability | history |
|:---|:---|:---|:---|
| `QoSProfile()` / `project_default()` | Reliable | Volatile | keep last 10 |
| `QoSProfile(depth)` | Reliable | Volatile | keep last `depth` |
| `reliable()` | Reliable | Volatile | keep last 10 |
| `parameters()` | Reliable | Volatile | keep last 10 |
| `best_effort()` | Best Effort | Volatile | keep last 10 |
| `sensor_data()` | Best Effort | Volatile | keep last 5 |

Deadline, Lifespan and Liveliness lease are infinite in every predefined
profile, and Liveliness is `AUTOMATIC`.

An invalid profile, or one whose depth does not fit the platform's RTPS
history, is a fatal error at endpoint creation: the error is logged and the
board restarts (on POSIX, the process exits).

## Upgrading from v0.5.x

### Integer depth calls still compile, but now create Reliable endpoints

```cpp
node.create_publisher<std_msgs::msg::String>("to_linux", 10);
node.create_subscription<std_msgs::msg::String>("to_stm", 10, callback);
```

| | v0.5.x | v0.6.0 |
|:---|:---|:---|
| reliability | Best Effort | Reliable |
| history depth | ignored | `depth` (keep last) |
| publisher durability | Transient Local announced, no history kept | Volatile |
| QoS matching | reliability only | reliability, durability, deadline and liveliness, as in DDS |

In v0.6.0 the integer becomes `QoSProfile(depth)`: Reliable, Volatile, keep
last `depth`. This is what `rclcpp` does with an integer depth. For existing
code, this means:

- **Publishers** keep up to `depth` samples to retransmit lost ones. They match
  both Reliable and Best Effort subscriptions. The depth must fit the platform's
  Reliable (stateful) history capacity, `rtps::Config::HISTORY_SIZE_STATEFUL`.
- **Publishers** are Volatile. v0.5.x publishers announced Transient Local but
  kept no history, so a Best Effort host subscription that requests Transient
  Local matched them and now does not. For such a topic, set
  `qos.durability = rtps::DurabilityKind_t::TRANSIENT_LOCAL` on the publisher.
- **Subscriptions** now request Reliable delivery, and a Reliable subscription
  does not match a Best Effort publisher. If the host publishes with Best Effort
  (for example `rclcpp::SensorDataQoS()`, or `ros2 topic pub --qos-reliability
  best_effort`), the subscription receives nothing. Make it Best Effort:

  ```cpp
  // v0.5.x
  node.create_subscription<sensor_msgs::msg::Image>("image", 10, callback);
  // v0.6.0: keep receiving from a Best Effort publisher
  node.create_subscription<sensor_msgs::msg::Image>(
      "image", mros2::QoSProfile::best_effort(), callback);
  ```

  A Best Effort subscription matches Best Effort and Reliable publishers, so it
  is the safe choice when the publisher's QoS is unknown. `ros2 topic info
  --verbose <topic>` shows the QoS of each endpoint on the host.

To keep the v0.5.x behavior for every endpoint, pass
`mros2::QoSProfile::best_effort()`. Its depth (10) must fit the platform's Best
Effort (stateless) history capacity, `rtps::Config::HISTORY_SIZE_STATELESS`;
lower `depth` if the platform configures less.

### Regenerate custom message headers

Run `mros2_header_generator` again for every custom message. Headers generated
by v0.5.x have three problems:

- They report a serialized size of 0. `publish()` uses the size to choose
  between its 100-byte inline buffer and a buffer of the message's size, so a
  message larger than 100 bytes overruns the inline buffer. v0.6.0 detects the
  overrun and stops with a fatal error.
- They write string lengths without the terminating NUL, so ROS 2 peers do not
  decode the strings correctly.
- They have no bounded decoder, so a truncated sample is read past its end.

The headers bundled with mros2 (`std_msgs`, `geometry_msgs`,
`sensor_msgs/Image`) are already up to date.

### Other changes

- mros2 and embeddedRTPS need C++17. The `mros2` CMake target requests it,
  and `mros2.h` stops the build with an error under an older standard.
- `shutdown()` stops every subscription callback and waits for those already
  running; see [Shutdown](#shutdown).
- Subscriptions reject nonzero `max_samples` and `max_bytes`: a Reader keeps no
  history to enforce them on. Set them on publishers only.

## Supported policies

| policy | values | notes |
|:---|:---|:---|
| `reliability` | `RELIABLE`, `BEST_EFFORT` | |
| `durability` | `VOLATILE`, `TRANSIENT_LOCAL` | Transient Local sends the publisher's history to subscriptions that join later and request Transient Local |
| `history`, `depth` | `KEEP_LAST` with `depth` > 0, `KEEP_ALL` | depth up to the platform's history capacity |
| `deadline` | infinite or whole milliseconds | finite values on Reliable endpoints only |
| `lifespan` | infinite or whole milliseconds | finite values on Reliable endpoints only |
| `liveliness` | `AUTOMATIC` | |
| `liveliness_lease_duration` | infinite or whole milliseconds | finite values on Reliable endpoints only |
| `max_samples`, `max_bytes` | 0 (unlimited) or a limit | publishers only; `max_samples` must not be less than a keep-last depth |

`QoSPolicy::validation_error(qos)` returns the reason a profile is rejected, or
`nullptr` if the profile is valid.

Deadline and Liveliness events can be observed with
`register_publisher_deadline_missed_callback()`,
`register_subscriber_deadline_missed_callback()`,
`register_subscriber_liveliness_lost_callback()` and
`register_subscriber_liveliness_recovered_callback()`. Each applies to the
publisher or subscription created last. Each call with a non-null callback
takes one of 16 slots. Slots are not reused, and a call returns false when none
are left. A null callback removes the endpoint's callback.

## Matching rules

A publisher (offered QoS) and a subscription (requested QoS) on the same topic
and type match only if every rule holds:

| policy | rule |
|:---|:---|
| reliability | Reliable offered, or Best Effort requested |
| durability | Transient Local offered, or Volatile requested |
| deadline | the offered period is not longer than the requested one; an infinite request accepts any offer |
| liveliness kind | mros2 offers `AUTOMATIC`, which meets only an `AUTOMATIC` request |
| liveliness lease | the offered lease is not longer than the requested one; an infinite request accepts any offer |

`QoSPolicy::is_compatible(offered, requested)` applies the same rules.

## Large messages

A message larger than 100 bytes after serialization is serialized once into a
buffer of its own size, which the writer keeps for sending in fragments and for
retransmission. If that buffer cannot be allocated, `publish()` returns false
and logs an error. This happens before the sample reaches the writer, so the
publisher counters (`publish_attempt_count()`, `allocation_failure_count()`,
...) do not change; they count only what happens inside the writer.

## Shutdown

`shutdown()` stops all subscription and QoS event callbacks and returns once no
callback is running, except a callback that called `shutdown()` itself. After
it returns, the application may release the state its callbacks use. Creating
an endpoint after `shutdown()` logs an error and returns an endpoint that
publishes nothing and receives nothing. `publish()` returns false after
`shutdown()`, also for a publisher created before it. The callbacks and
publishers of a shut-down node stay inactive, even if a node is created again. With the default
configurations (one participant) a node cannot be created again after
`shutdown()`: restart the board instead.
