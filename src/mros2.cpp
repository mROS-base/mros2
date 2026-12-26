#include "mros2.h"
#include "mros2/error_handler.h"
#include "mros2/callback_gate.h"
#include "mros2/decode_allocation.h"
#include "mros2/message_decode.h"
#include "mros2/name_length.h"
#include "mros2/serialized_sample.h"

#include <rtps/rtps.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <utility>

#ifdef __MBED__
#include "mbed.h"
#else /* __MBED__ */
#include "mros2_config.h"
#include "cmsis_os.h"
#endif /* __MBED__ */

namespace mros2
{

#ifndef MROS2_FRAGMENT_BUFFER_SIZE
#define MROS2_FRAGMENT_BUFFER_SIZE 1024
#endif
  static_assert(MROS2_FRAGMENT_BUFFER_SIZE >= 8 &&
                    MROS2_FRAGMENT_BUFFER_SIZE <= 1400,
                "fragment buffer must fit the RTPS UDP MTU budget");
  // The serialized sample is padded to a multiple of 4 bytes in place.
  static_assert(MROS2_FRAGMENT_BUFFER_SIZE % 4 == 0,
                "fragment buffer size must be a multiple of 4");

  // The budget is shared by every decode on the reader thread
  // (decode_allocation.h).
  static_assert(rtps::Config::THREAD_POOL_NUM_READERS == 1,
                "the decode allocation budget assumes one reader thread");

} /* namespace mros2 */

// Replaced by a platform that can query its heap (see
// mros2/decode_allocation.h).
extern "C" __attribute__((weak)) size_t mros2_platform_largest_free_block(void)
{
  return SIZE_MAX;
}

namespace mros2
{
  rtps::Domain *domain_ptr = NULL;
  // Cleared by shutdown(); endpoint creation reads it once.
  std::atomic<rtps::Participant *> part_ptr{nullptr};
  std::atomic<bool> completeNodeInit{false};
  // Cleared by shutdown() while other tasks may read them: read each one
  // once into a local before using it.
  std::atomic<rtps::Writer *> pub_ptr{nullptr};
  std::atomic<rtps::Reader *> sub_ptr{nullptr};

  // Incremented by shutdown(). Callbacks and publishers remember the
  // generation they were created in and stay inactive after a shutdown(),
  // even if a node is created again and the callback gate reopens.
  std::atomic<uint32_t> node_generation{0};

  struct SubscribeDataType
  {
    std::array<uint8_t, sizeof(void (*)())> callbackBytes{};
    bool hasCallback = false;
    uint32_t generation = 0;
  };
  constexpr size_t MAX_SUBSCRIBER_CALLBACK_SLOTS =
      rtps::Config::NUM_STATEFUL_READERS +
      rtps::Config::NUM_STATELESS_READERS;
  std::array<SubscribeDataType, MAX_SUBSCRIBER_CALLBACK_SLOTS>
      subscriber_callback_slots{};
  std::atomic<size_t> subscriber_callback_slot_count{0};

  // Every application callback (subscriptions and QoS events) runs through
  // this gate, so shutdown() can stop them and wait for the running ones.
  CallbackGate application_callback_gate;
  // How long shutdown() sleeps between checks while it waits for running
  // callbacks. 10 ms is at least one tick at 100 Hz, so the wait yields.
  constexpr uint32_t SHUTDOWN_POLL_MS = 10;

  struct QosEventCallback
  {
    void (*callback)(void *) = nullptr;
    void *arg = nullptr;
    uint32_t generation = 0;
  };
  constexpr size_t MAX_QOS_EVENT_CALLBACKS = 16;
  std::array<QosEventCallback, MAX_QOS_EVENT_CALLBACKS> qos_event_callbacks{};
  std::atomic<size_t> qos_event_callback_count{0};

  void qosEventTrampoline(void *args)
  {
    const QosEventCallback *event = static_cast<QosEventCallback *>(args);
    CallbackGateScope scope(application_callback_gate);
    if (!scope.entered() || event == nullptr || event->callback == nullptr ||
        event->generation != node_generation.load()) {
      return;
    }
    event->callback(event->arg);
  }

  // The registered callback runs through the gate. Returns false when no
  // slot is left; a null callback clears the endpoint's callback.
  template <class Register>
  bool registerQosEventCallback(void (*callback)(void *), void *arg,
                                Register registerOnEndpoint)
  {
    if (callback == nullptr) {
      registerOnEndpoint(nullptr, nullptr);
      return true;
    }
    const size_t slot =
        qos_event_callback_count.fetch_add(1, std::memory_order_relaxed);
    if (slot >= qos_event_callbacks.size()) {
      qos_event_callback_count.fetch_sub(1, std::memory_order_relaxed);
      MROS2_ERROR("[MROS2LIB] QoS event callback slots exhausted");
      return false;
    }
    qos_event_callbacks[slot].callback = callback;
    qos_event_callbacks[slot].arg = arg;
    qos_event_callbacks[slot].generation = node_generation.load();
    registerOnEndpoint(qosEventTrampoline, &qos_event_callbacks[slot]);
    return true;
  }

  // The participant of the node, or nullptr when no node exists or it has
  // been shut down: endpoints are created only on an active node.
  rtps::Participant *activeParticipant()
  {
    rtps::Participant *const participant = part_ptr.load();
    return completeNodeInit.load() ? participant : nullptr;
  }

#define SUB_MSG_SIZE 4 // addr size
  osMessageQueueId_t subscriber_msg_queue_id;

  uint8_t endpointId = 0;
  uint32_t subCbArray[10];

  /* Callback function to set the boolean to true upon a match */
  void setTrue(void *args)
  {
    *static_cast<std::atomic<bool> *>(args) = true;
  }

  std::atomic<bool> subMatched{false};
  std::atomic<bool> pubMatched{false};

  void pubMatch(void *args)
  {
    if (args != nullptr) {
      *static_cast<std::atomic<bool> *>(args) = true;
    }
    MROS2_DEBUG("[MROS2LIB] publisher matched with remote subscriber");
  }

  void subMatch(void *args)
  {
    if (args != nullptr) {
      *static_cast<std::atomic<bool> *>(args) = true;
    }
    MROS2_DEBUG("[MROS2LIB] subscriber matched with remote publisher");
  }

/*
 *  Initialization of the mros2 environment
 */
#ifdef __MBED__
  Thread *mros2_init_thread;
#endif /* __MBED__ */
  void init(int argc, char *argv[])
  {
#ifdef __MBED__
    mros2_init_thread = new Thread(osPriorityAboveNormal, 5000, nullptr, "mros2Thread");
    mros2_init_thread->start(callback(mros2_init, (void *)NULL));
#else  /* __MBED__ */
    osThreadAttr_t attributes{};

    attributes.name = "mros2Thread";
    attributes.stack_size = 5000;
    attributes.priority = (osPriority_t)24;

    if (osThreadNew(mros2_init, NULL, &attributes) == nullptr) {
      MROS2_ERROR("[MROS2LIB] ERROR: mros2 init thread creation failed");
      handle_fatal_error(ErrorCode::RESOURCE_EXHAUSTED,
                         "mros2_init_thread");
    }
#endif /* __MBED__ */
  }

  void mros2_init(void *args)
  {
    osStatus_t ret;

    MROS2_DEBUG("[MROS2LIB] mros2_init task start");

#ifndef __MBED__
    MX_LWIP_Init();
    MROS2_DEBUG("[MROS2LIB] Initializing lwIP complete");
#endif /* __MBED__ */

    static rtps::Domain domain;
    domain_ptr = &domain;

#ifndef __MBED__
    subscriber_msg_queue_id = osMessageQueueNew(SUB_MSG_COUNT, SUB_MSG_SIZE, NULL);
    if (subscriber_msg_queue_id == NULL)
    {
      MROS2_ERROR("[MROS2LIB] ERROR: mros2 init failed");
      return;
    }
#endif /* __MBED__ */

    /* wait until participant(node) is created */
    while (!completeNodeInit)
    {
      osDelay(100);
    }
    // A failed start leaves no RTPS task running, so nothing would ever be
    // discovered or sent.
    if (!domain.completeInit())
    {
      handle_fatal_error(ErrorCode::RESOURCE_EXHAUSTED, "Domain::completeInit");
    }
    MROS2_DEBUG("[MROS2LIB] Initializing Domain complete");

    while (!subMatched && !pubMatched)
    {
      osDelay(1000);
    }

    MROS2_DEBUG("[MROS2LIB] mros2_init task end");

    ret = osThreadTerminate(NULL);
    if (ret != osOK)
    {
      MROS2_ERROR("[MROS2LIB] ERROR: mros2_init() task terminate error %d", ret);
    }
  }

  void shutdown()
  {
    MROS2_DEBUG("[MROS2LIB] shutdown() called");

    // 1. No new endpoints, publishes or subscription lookups.
    completeNodeInit = false;
    ++node_generation;
    part_ptr = nullptr;
    pub_ptr = nullptr;
    sub_ptr = nullptr;

    // 2. Stop every subscription and QoS event callback, and wait for the
    //    ones already running, so the application may release the state its
    //    callbacks use once shutdown() returns. A callback that calls
    //    shutdown() itself is not waited for.
    application_callback_gate.close([] { osDelay(SHUTDOWN_POLL_MS); });

    // 3. Reset match state.
    subMatched = false;
    pubMatched = false;

    // The Domain and its tasks keep running: shutdown() only detaches this
    // node from its endpoints, which are not destroyed. A board is usually
    // restarted rather than shut down.

    MROS2_DEBUG("[MROS2LIB] shutdown() complete");
  }

  /*
   *  Node functions
   */
  // Stops like an invalid QoS profile: an endpoint with such a name would
  // not meet the ROS 2 one it is meant for.
  static void checkName(const char *function, const std::string& name,
                        bool topic)
  {
    const char *error = detail::nameError(name.c_str(), topic);
    if (error != nullptr)
    {
      MROS2_ERROR("[MROS2LIB] %s(\"%s\"): not a valid ROS 2 %s name: %s",
                  function, name.c_str(), topic ? "topic" : "node", error);
      handle_fatal_error(ErrorCode::INVALID_NAME,
                         (std::string(function) + ":" + name).c_str());
    }
  }

  // The topic name without the leading '/' of an absolute name.
  static std::string relativeTopicName(const std::string& name)
  {
    return !name.empty() && name[0] == '/' ? name.substr(1) : name;
  }

  Node Node::create_node(std::string node_name)
  {
    MROS2_DEBUG("[MROS2LIB] create_node");
    checkName("create_node", node_name, false);
    MROS2_DEBUG("[MROS2LIB] start creating participant");

    while (domain_ptr == NULL)
    {
      osDelay(100);
    }

    Node node;
    node.part = domain_ptr->createParticipant();
    /* TODO: utilize node name */
    node.node_name = node_name;
    part_ptr = node.part;
    if (node.part == nullptr)
    {
      MROS2_ERROR("[MROS2LIB] ERROR: create_node() failed");
      handle_fatal_error(ErrorCode::NODE_CREATION_FAILED, "create_node");
    }
    // Let the callbacks of endpoints created on this node run.
    application_callback_gate.open();
    completeNodeInit = true;

    MROS2_DEBUG("[MROS2LIB] successfully created participant");
    return node;
  }

  // Creating a writer or reader fails if a name does not fit; say which one.
  static void reportLongNames(const char *function, const std::string& topic_name,
                              const char *type_name)
  {
    const size_t topicSize = detail::nameSize(("rt/" + topic_name).c_str());
    if (topicSize > rtps::Config::MAX_TOPICNAME_LENGTH)
    {
      MROS2_ERROR("[MROS2LIB] %s(%s): the topic name is too long; raise "
                  "MAX_TOPICNAME_LENGTH to %u or more, now %u (see "
                  "platform/rtps/config.h)",
                  function, topic_name.c_str(),
                  static_cast<unsigned>(topicSize),
                  static_cast<unsigned>(rtps::Config::MAX_TOPICNAME_LENGTH));
    }
    const size_t typeSize = detail::nameSize(type_name);
    if (typeSize > rtps::Config::MAX_TYPENAME_LENGTH)
    {
      MROS2_ERROR("[MROS2LIB] %s(%s): the type name %s is too long; raise "
                  "MAX_TYPENAME_LENGTH to %u or more, now %u (see "
                  "platform/rtps/config.h)",
                  function, topic_name.c_str(), type_name,
                  static_cast<unsigned>(typeSize),
                  static_cast<unsigned>(rtps::Config::MAX_TYPENAME_LENGTH));
    }
  }

  /*
   *  Publisher functions
   */
  template <class T>
  Publisher Node::create_publisher(const std::string& name, const QoSProfile& qos)
  {
    checkName("create_publisher", name, true);
    const std::string topic_name = relativeTopicName(name);
    static_assert(
        detail::TypeNameFits<T, detail::StaticTypeNameSize<T>::value,
                             rtps::Config::MAX_TYPENAME_LENGTH>::value,
        "type name too long");
    rtps::Participant *const participant = activeParticipant();
    if (participant == nullptr)
    {
      MROS2_ERROR("[MROS2LIB] create_publisher(%s): node is shut down",
                  topic_name.c_str());
      Publisher inactive;
      inactive.topic_name = topic_name;
      return inactive;
    }
    const uint32_t physical_history_capacity =
        QoSPolicy::writer_history_capacity(qos,
                                           rtps::Config::HISTORY_SIZE_STATEFUL,
                                           rtps::Config::HISTORY_SIZE_STATELESS);
    if (!QoSPolicy::validate(qos, physical_history_capacity))
    {
      MROS2_ERROR("[MROS2LIB] invalid publisher QoS for %s: %s",
                  topic_name.c_str(),
                  QoSPolicy::validation_error(qos,
                                              physical_history_capacity));
      handle_fatal_error(ErrorCode::INVALID_QOS_PROFILE,
                        ("create_publisher:" + topic_name).c_str());
    }

    // Select Stateful (RELIABLE) or Stateless (BEST_EFFORT) from the QoS profile.
    bool reliable = (qos.reliability == rtps::ReliabilityKind_t::RELIABLE);

    // RELIABLE user-data writers should use the matched reader locator directly.
  // In WSL2/Wi-Fi validation runs, relying on multicast after discovery can produce a
    // confusing "matched but no data received" state with some ROS 2 endpoints.
    bool enforce_unicast = reliable;

    // Create the writer with the full QoS profile.
    rtps::Writer *writer = domain_ptr->createWriter(
        *participant,
        ("rt/" + topic_name).c_str(),
        message_traits::TypeName<T *>().value(),
        reliable,
        qos.reliability,
        qos.durability,
        enforce_unicast,
        qos.deadline_ms(),
        qos.lifespan_ms(),
        qos.liveliness_lease_ms(),
        static_cast<uint32_t>(qos.history),
        qos.depth,
        qos.max_samples,
        qos.max_bytes);

    if (writer == nullptr)
    {
      // First: on Mbed, MROS2_ERROR stops the program.
      reportLongNames("create_publisher", topic_name,
                      message_traits::TypeName<T *>().value());
      MROS2_ERROR("[MROS2LIB] ERROR: failed to create writer in create_publisher()");
      handle_fatal_error(ErrorCode::WRITER_CREATION_FAILED,
                        ("create_publisher:" + topic_name).c_str());
    }

    Publisher pub;
    pub_ptr = writer;
    pub.writer_ = writer;
    pub.generation_ = node_generation.load();
    pub.topic_name = topic_name;

    // Apply full QoS settings to the writer
    writer->setDeadlineMs(qos.deadline_ms());
    writer->setLifespanMs(qos.lifespan_ms());
    writer->setLivelinessLeaseMs(qos.liveliness_lease_ms());
    writer->setResourceLimits(qos.max_samples, qos.max_bytes);
    writer->setKeepAll(qos.history == HistoryKind::KEEP_ALL);
    writer->setHistoryDepth(qos.history == HistoryKind::KEEP_LAST ? qos.depth : 0);

    /* Register callback to ensure that a publisher is matched to the writer before sending messages */
    participant->registerOnNewSubscriberMatchedCallback(pubMatch, &subMatched);
    if (writer->getNumMatchedReader() > 0) {
      pubMatch(&subMatched);
    }

    MROS2_DEBUG("[MROS2LIB] create_publisher complete.");
    return pub;
  }

  template <class T>
  bool Publisher::publish(T &msg)
  {
    rtps::Writer *const writer = writer_;
    if (writer == nullptr || !completeNodeInit.load() ||
        generation_ != node_generation.load()) {
      return false;
    }

    if (!HasBoundedSerializer<T>::value)
    {
      // The header has no serializeRawTo(): it comes from an older
      // mros2_header_generator or was written by hand. Its copyToBuf()
      // writes without knowing how large the buffer is, so publishing it
      // could write past the buffer. Publish nothing; report it once per
      // message type.
      static std::atomic<bool> reportedUnbounded{false};
      if (!reportedUnbounded.exchange(true))
      {
        MROS2_ERROR("[MROS2LIB] publish(%s): the message header has no "
                    "serializeRawTo(), so nothing is published; regenerate "
                    "it with mros2_header_generator (see docs/qos.md)",
                    topic_name.c_str());
      }
      return false;
    }

    constexpr size_t kInlineBufferSize = 100;
    const uint32_t serializedSize = msg.calcTotalSize();
    if (serializedSize <= 4)
    {
      // No payload: a message type with no fields. ROS 2 serializes such a
      // type with one placeholder byte, so peers could not decode an empty
      // sample. Publish nothing; report it once per message type.
      static std::atomic<bool> reportedEmpty{false};
      if (!reportedEmpty.exchange(true))
      {
        MROS2_ERROR("[MROS2LIB] publish(%s): the message has no payload, so "
                    "nothing is published; a type with no fields needs a "
                    "placeholder field (see docs/qos.md)",
                    topic_name.c_str());
      }
      return false;
    }
    if (kInlineBufferSize < serializedSize)
    {
      if (!rtps::fragmentedPublicationValid(true, serializedSize)) {
        return writer->newChangeCallback(
                   rtps::ChangeKind_t::ALIVE,
                   rtps::CacheChange::SerializerCallback{},
                   serializedSize) != nullptr;
      }
      // Serialize the whole sample now. The writer reads it in fragments,
      // both for the first transmission and for any retransmission. If the
      // buffer cannot be allocated, the sample is not published.
      SerializedSample sample = SerializedSample::serialize(msg, serializedSize);
      if (!sample.valid()) {
        MROS2_ERROR("[MROS2LIB] publish(%s): could not serialize a %u-byte "
                    "sample (size too large to allocate, no memory, or "
                    "calcTotalSize() differs from the bytes written)",
                    topic_name.c_str(), static_cast<unsigned>(serializedSize));
        return false;
      }
      auto func = [sample](rtps::CacheChange::SerializerOperation operation) mutable
      {
        if (operation == rtps::CacheChange::SerializerOperation::RESET)
        {
          sample.rewind();
          return std::make_pair(
              static_cast<uint8_t *>(nullptr),
              static_cast<rtps::DataSize_t>(0));
        }
        const auto fragment = sample.nextFragment(MROS2_FRAGMENT_BUFFER_SIZE);
        return std::make_pair(fragment.first,
                              static_cast<rtps::DataSize_t>(fragment.second));
      };
      return writer->newChangeCallback(rtps::ChangeKind_t::ALIVE, func,
                                       serializedSize) != nullptr;
    }

    std::array<uint8_t, kInlineBufferSize> inlineBuffer{};
    inlineBuffer[1] = 1; // CDR little-endian encapsulation header
    const SerializedBody body = serializeBody(
        msg, inlineBuffer.data() + 4, kInlineBufferSize - 4);
    const uint32_t written = body.written + 4;
    if (!body.fit || written != serializedSize)
    {
      // calcTotalSize() and serializeRawTo() disagree, so the header was
      // edited by hand. serializeRawTo() stopped at the end of the buffer;
      // nothing is published.
      MROS2_ERROR("[MROS2LIB] publish(%s): the message does not serialize "
                  "to the %u bytes calcTotalSize() reported; nothing is "
                  "published",
                  topic_name.c_str(), static_cast<unsigned>(serializedSize));
      return false;
    }
    return writer->newChange(rtps::ChangeKind_t::ALIVE, inlineBuffer.data(),
                             written) != nullptr;
  }

  bool Publisher::matched() const
  {
    return writer_ != nullptr && writer_->getNumMatchedReader() > 0;
  }

  uint32_t Publisher::matched_reader_count() const
  {
    return writer_ == nullptr ? 0 : writer_->getNumMatchedReader();
  }

  uint32_t Publisher::publish_attempt_count() const
  {
    return writer_ == nullptr ? 0 : writer_->getPublishAttemptCount();
  }

  uint32_t Publisher::publish_accept_count() const
  {
    return writer_ == nullptr ? 0 : writer_->getPublishAcceptCount();
  }

  uint32_t Publisher::resource_reject_count() const
  {
    return writer_ == nullptr ? 0 : writer_->getResourceRejectCount();
  }

  uint32_t Publisher::allocation_failure_count() const
  {
    return writer_ == nullptr ? 0 : writer_->getAllocationFailureCount();
  }

  uint32_t Publisher::local_send_failure_count() const
  {
    return writer_ == nullptr ? 0 : writer_->getLocalSendFailureCount();
  }

  uint32_t Publisher::control_send_failure_count() const
  {
    return writer_ == nullptr ? 0 : writer_->getControlSendFailureCount();
  }

  uint32_t Publisher::history_depth() const
  {
    return writer_ == nullptr ? 0 : writer_->getHistoryDepth();
  }

  uint32_t Publisher::history_count() const
  {
    return writer_ == nullptr ? 0 : writer_->getHistoryCount();
  }

  uint32_t Publisher::history_bytes() const
  {
    return writer_ == nullptr ? 0 : writer_->getHistoryBytes();
  }

  uint32_t Publisher::acknack_receive_count() const
  { return writer_ == nullptr ? 0 : writer_->getAckNackReceiveCount(); }
  uint32_t Publisher::acknack_accept_count() const
  { return writer_ == nullptr ? 0 : writer_->getAckNackAcceptCount(); }
  uint32_t Publisher::acknack_stale_drop_count() const
  { return writer_ == nullptr ? 0 : writer_->getAckNackStaleDropCount(); }
  uint32_t Publisher::acknack_unknown_reader_drop_count() const
  { return writer_ == nullptr ? 0 : writer_->getAckNackUnknownReaderDropCount(); }
  uint32_t Publisher::acknack_best_effort_drop_count() const
  { return writer_ == nullptr ? 0 : writer_->getAckNackBestEffortDropCount(); }
  uint32_t Publisher::acknack_gap_response_count() const
  { return writer_ == nullptr ? 0 : writer_->getAckNackGapResponseCount(); }
  uint32_t Publisher::acknack_data_response_count() const
  { return writer_ == nullptr ? 0 : writer_->getAckNackDataResponseCount(); }
  uint32_t Publisher::acknack_deferred_response_count() const
  { return writer_ == nullptr ? 0 : writer_->getAckNackDeferredResponseCount(); }

  bool Publisher::set_transmission_held(bool held)
  {
    if (writer_ == nullptr) {
      return false;
    }
    writer_->setTransmissionHeld(held);
    return true;
  }

  /*
   *  Subscriber functions
   */
  template <class T>
  Subscriber Node::create_subscription(const std::string& name, const QoSProfile& qos, void (*fp)(T *))
  {
    checkName("create_subscription", name, true);
    const std::string topic_name = relativeTopicName(name);
    static_assert(
        detail::TypeNameFits<T, detail::StaticTypeNameSize<T>::value,
                             rtps::Config::MAX_TYPENAME_LENGTH>::value,
        "type name too long");
    rtps::Participant *const participant = activeParticipant();
    if (participant == nullptr)
    {
      MROS2_ERROR("[MROS2LIB] create_subscription(%s): node is shut down",
                  topic_name.c_str());
      Subscriber inactive;
      inactive.topic_name = topic_name;
      return inactive;
    }
    // There is no history capacity to check, because a Reader keeps no
    // history. validate_reader() rejects the Resource Limits that the Reader
    // cannot enforce.
    if (!QoSPolicy::validate_reader(qos))
    {
      MROS2_ERROR("[MROS2LIB] invalid subscriber QoS for %s: %s",
                  topic_name.c_str(), QoSPolicy::reader_validation_error(qos));
      handle_fatal_error(ErrorCode::INVALID_QOS_PROFILE,
                        ("create_subscription:" + topic_name).c_str());
    }

    // Select Stateful (RELIABLE) or Stateless (BEST_EFFORT) from the QoS profile.
    bool reliable = (qos.reliability == rtps::ReliabilityKind_t::RELIABLE);

    Subscriber sub;
    sub.topic_name = topic_name;
    if (fp == nullptr) {
      MROS2_ERROR("[MROS2LIB] subscriber callback is null");
      handle_fatal_error(ErrorCode::READER_CREATION_FAILED,
                         ("create_subscription:" + topic_name).c_str());
    }

    const size_t callback_slot = subscriber_callback_slot_count.fetch_add(
        1, std::memory_order_relaxed);
    if (callback_slot >= subscriber_callback_slots.size()) {
      MROS2_ERROR("[MROS2LIB] subscriber callback slots exhausted");
      handle_fatal_error(ErrorCode::READER_CREATION_FAILED,
                         ("create_subscription:" + topic_name).c_str());
    }

    // Install the callback before Participant admission. A retained remote
    // endpoint can match immediately, and Best Effort Transient Local replay
    // has no ACKNACK retry after a callback-registration race.
    SubscribeDataType *callback_data =
        &subscriber_callback_slots[callback_slot];
    static_assert(
        sizeof(fp) <= sizeof(callback_data->callbackBytes),
        "subscriber callback slot cannot represent this function pointer");
    std::memcpy(
        callback_data->callbackBytes.data(), &fp, sizeof(fp));
    callback_data->generation = node_generation.load();
    callback_data->hasCallback = true;

    // Create the reader with the full QoS profile.
    rtps::Reader *reader = domain_ptr->createReader(
        *participant,
        ("rt/" + topic_name).c_str(),
        message_traits::TypeName<T *>().value(),
        reliable,
        qos.reliability,
        qos.durability,
        {0},
        qos.deadline_ms(),
        qos.lifespan_ms(),
        qos.liveliness_lease_ms(),
        static_cast<uint32_t>(qos.history),
        qos.depth,
        Subscriber::callback_handler<T>,
        callback_data,
        Subscriber::payload_validator<T>,
        callback_data);

    if (reader == nullptr)
    {
      // First: on Mbed, MROS2_ERROR stops the program.
      reportLongNames("create_subscription", topic_name,
                      message_traits::TypeName<T *>().value());
      MROS2_ERROR("[MROS2LIB] ERROR: failed to create reader in create_subscription()");
      handle_fatal_error(ErrorCode::READER_CREATION_FAILED,
                        ("create_subscription:" + topic_name).c_str());
    }

    sub.reader_ = reader;
    sub_ptr = reader;

    /* Register callback to ensure that a subscriber is matched to the reader before receiving messages */
    participant->registerOnNewPublisherMatchedCallback(subMatch, &pubMatched);
    if (reader->getNumMatchedWriters() > 0) {
      subMatch(&pubMatched);
    }

    MROS2_DEBUG("[MROS2LIB] create_subscription complete.");
    return sub;
  }

  bool Subscriber::matched() const
  {
    return reader_ != nullptr && reader_->getNumMatchedWriters() > 0;
  }

  uint32_t Subscriber::matched_writer_count() const
  {
    return reader_ == nullptr ? 0 : reader_->getNumMatchedWriters();
  }

  bool Subscriber::writer_alive() const
  {
    return reader_ != nullptr && reader_->isWriterAlive();
  }

  uint32_t Subscriber::deadline_missed_count() const
  {
    return reader_ == nullptr ? 0 : reader_->getDeadlineMissedCount();
  }

  uint32_t Subscriber::received_count() const
  {
    return reader_ == nullptr ? 0 : reader_->getReceivedCount();
  }

  uint32_t Subscriber::accepted_before_match_count() const
  {
    return reader_ == nullptr ? 0 : reader_->getAcceptedBeforeMatchCount();
  }

  uint32_t Subscriber::out_of_order_drop_count() const
  {
    return reader_ == nullptr ? 0 : reader_->getOutOfOrderDropCount();
  }

  uint32_t Subscriber::unmatched_writer_drop_count() const
  {
    return reader_ == nullptr ? 0 : reader_->getUnmatchedWriterDropCount();
  }

  uint32_t Subscriber::unsupported_payload_drop_count() const
  {
    return reader_ == nullptr
               ? 0
               : reader_->getUnsupportedPayloadDropCount();
  }

  uint32_t Subscriber::gap_received_count() const
  {
    return reader_ == nullptr ? 0 : reader_->getGapReceivedCount();
  }

  uint32_t Subscriber::control_send_failure_count() const
  {
    return reader_ == nullptr ? 0 : reader_->getControlSendFailureCount();
  }

  uint32_t Subscriber::liveliness_lost_count() const
  {
    return reader_ == nullptr ? 0 : reader_->getLivelinessLostCount();
  }

  uint32_t Subscriber::liveliness_recovered_count() const
  {
    return reader_ == nullptr ? 0 : reader_->getLivelinessRecoveredCount();
  }

  void Subscriber::check_liveliness()
  {
    if (reader_ != nullptr) {
      reader_->checkLiveliness();
    }
  }

  template <class T>
  bool Subscriber::payload_validator(
      void *callee, const rtps::ReaderCacheChange &cacheChange)
  {
    return callee != nullptr &&
           validateSerializedPayload<T>(cacheChange.getData(),
                                        cacheChange.getDataSize());
  }

  template <class T>
  void Subscriber::callback_handler(void *callee, const rtps::ReaderCacheChange &cacheChange)
  {
    if (callee == nullptr || cacheChange.getData() == nullptr ||
        cacheChange.getDataSize() < 4 ||
        cacheChange.getData()[0] != 0 ||
        cacheChange.getData()[1] != 1) {
      return;
    }
    // Held until the application callback returns: shutdown() waits for it.
    CallbackGateScope scope(application_callback_gate);
    if (!scope.entered()) {
      return;
    }
    SubscribeDataType *sub = static_cast<SubscribeDataType *>(callee);
    if (!sub->hasCallback || sub->generation != node_generation.load()) {
      return;
    }

    T msg;
    const uint8_t *cacheData = cacheChange.getData();
    {
      // The decoder checks each allocation against this sample's budget
      // first (decode_allocation.h). A refused one is reported; a malformed
      // sample is dropped silently, as before.
      DecodeBudgetScope budget;
      if (!copyMessageFromBoundedBuffer(
              msg, &cacheData[4], cacheChange.getDataSize() - 4U)) {
        if (budget.refused() != 0) {
          MROS2_ERROR("[MROS2LIB] subscription: dropped a %u-byte sample, "
                      "its %lu-byte block did not fit in what the heap's "
                      "largest free block had left",
                      static_cast<unsigned>(cacheChange.getDataSize() - 4U),
                      static_cast<unsigned long>(budget.refused()));
        }
        return;
      }
    }

    void (*fp)(T *) = nullptr;
    std::memcpy(&fp, sub->callbackBytes.data(), sizeof(fp));
    if (fp != nullptr) {
      fp(&msg);
    }
  }

  /*
   *  Other utility functions
   */
  void spin()
  {
    while (true)
    {
#ifndef __MBED__
      osStatus_t ret;
      SubscribeDataType *msg;
      ret = osMessageQueueGet(subscriber_msg_queue_id, &msg, NULL, osWaitForever);
      if (ret != osOK)
      {
        MROS2_ERROR("[MROS2LIB] ERROR: mros2 spin() wait error %d", ret);
      }
#else  /* __MBED__ */
      // The queue above seems not to be pushed anywhere. So just sleep.
      ThisThread::sleep_for(1s);
#endif /* __MBED__ */
    }
  }

  void printRxStats()
  {
    if (domain_ptr != NULL) {
      domain_ptr->printRxStats();
    } else {
      MROS2_ERROR("[MROS2LIB] Domain not initialized, cannot print RxStats");
    }
  }

  void resetRxStats()
  {
    if (domain_ptr != NULL) {
      domain_ptr->resetRxStats();
    } else {
      MROS2_ERROR("[MROS2LIB] Domain not initialized, cannot reset RxStats");
    }
  }

  bool publisher_matched()
  {
    rtps::Writer *const writer = pub_ptr;
    return subMatched ||
           (writer != nullptr && writer->getNumMatchedReader() > 0);
  }

  bool publisher_has_matched_reader()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer != nullptr && writer->getNumMatchedReader() > 0;
  }

  uint32_t publisher_matched_reader_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer != nullptr ? writer->getNumMatchedReader() : 0;
  }

  bool subscriber_matched()
  {
    rtps::Reader *const reader = sub_ptr;
    return pubMatched ||
           (reader != nullptr && reader->getNumMatchedWriters() > 0);
  }

  bool subscriber_writer_alive()
  {
    rtps::Reader *const reader = sub_ptr;
    return reader == nullptr ? false : reader->isWriterAlive();
  }

  uint32_t publisher_deadline_missed_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getDeadlineMissedCount();
  }

  uint32_t publisher_lifespan_drop_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getLifespanDropCount();
  }

  uint32_t publisher_publish_attempt_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getPublishAttemptCount();
  }

  uint32_t publisher_publish_accept_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getPublishAcceptCount();
  }

  uint32_t publisher_resource_reject_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getResourceRejectCount();
  }

  uint32_t publisher_allocation_failure_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getAllocationFailureCount();
  }

  uint32_t publisher_local_send_failure_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getLocalSendFailureCount();
  }

  uint32_t publisher_control_send_failure_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getControlSendFailureCount();
  }

  uint32_t publisher_history_depth()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getHistoryDepth();
  }

  uint32_t publisher_history_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getHistoryCount();
  }

  uint32_t publisher_history_bytes()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getHistoryBytes();
  }

  uint32_t publisher_acknack_receive_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getAckNackReceiveCount();
  }

  uint32_t publisher_acknack_accept_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getAckNackAcceptCount();
  }

  uint32_t publisher_acknack_stale_drop_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getAckNackStaleDropCount();
  }

  uint32_t publisher_acknack_unknown_reader_drop_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getAckNackUnknownReaderDropCount();
  }

  uint32_t publisher_acknack_best_effort_drop_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getAckNackBestEffortDropCount();
  }

  uint32_t publisher_acknack_gap_response_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getAckNackGapResponseCount();
  }

  uint32_t publisher_acknack_data_response_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getAckNackDataResponseCount();
  }

  uint32_t publisher_acknack_deferred_response_count()
  {
    rtps::Writer *const writer = pub_ptr;
    return writer == nullptr ? 0 : writer->getAckNackDeferredResponseCount();
  }

  bool publisher_set_transmission_held(bool held)
  {
    rtps::Writer *const writer = pub_ptr;
    if (writer == nullptr) return false;
    writer->setTransmissionHeld(held);
    return true;
  }

  uint32_t subscriber_deadline_missed_count()
  {
    rtps::Reader *const reader = sub_ptr;
    return reader == nullptr ? 0 : reader->getDeadlineMissedCount();
  }

  uint32_t subscriber_received_count()
  {
    rtps::Reader *const reader = sub_ptr;
    return reader == nullptr ? 0 : reader->getReceivedCount();
  }

  uint32_t subscriber_accepted_before_match_count()
  {
    rtps::Reader *const reader = sub_ptr;
    return reader == nullptr ? 0 : reader->getAcceptedBeforeMatchCount();
  }

  uint32_t subscriber_out_of_order_drop_count()
  {
    rtps::Reader *const reader = sub_ptr;
    return reader == nullptr ? 0 : reader->getOutOfOrderDropCount();
  }

  uint32_t subscriber_unmatched_writer_drop_count()
  {
    rtps::Reader *const reader = sub_ptr;
    return reader == nullptr ? 0 : reader->getUnmatchedWriterDropCount();
  }

  uint32_t subscriber_unsupported_payload_drop_count()
  {
    rtps::Reader *const reader = sub_ptr;
    return reader == nullptr
               ? 0
               : reader->getUnsupportedPayloadDropCount();
  }

  uint32_t subscriber_gap_received_count()
  {
    rtps::Reader *const reader = sub_ptr;
    return reader == nullptr ? 0 : reader->getGapReceivedCount();
  }

  uint32_t subscriber_control_send_failure_count()
  {
    rtps::Reader *const reader = sub_ptr;
    return reader == nullptr ? 0 : reader->getControlSendFailureCount();
  }

  uint32_t subscriber_liveliness_lost_count()
  {
    rtps::Reader *const reader = sub_ptr;
    return reader == nullptr ? 0 : reader->getLivelinessLostCount();
  }

  uint32_t subscriber_liveliness_recovered_count()
  {
    rtps::Reader *const reader = sub_ptr;
    return reader == nullptr ? 0 : reader->getLivelinessRecoveredCount();
  }

  void subscriber_check_liveliness()
  {
    rtps::Reader *const reader = sub_ptr;
    if (reader != nullptr) {
      reader->checkLiveliness();
    }
  }

  bool register_publisher_deadline_missed_callback(void (*cb)(void *),
                                                    void *arg)
  {
    rtps::Writer *const writer = pub_ptr;
    if (writer == nullptr) return false;
    return registerQosEventCallback(
        cb, arg, [writer](void (*callback)(void *), void *callbackArg) {
          writer->setDeadlineMissedCallback(callback, callbackArg);
        });
  }

  bool register_subscriber_deadline_missed_callback(void (*cb)(void *),
                                                     void *arg)
  {
    rtps::Reader *const reader = sub_ptr;
    if (reader == nullptr) return false;
    return registerQosEventCallback(
        cb, arg, [reader](void (*callback)(void *), void *callbackArg) {
          reader->setDeadlineMissedCallback(callback, callbackArg);
        });
  }

  bool register_subscriber_liveliness_lost_callback(void (*cb)(void *),
                                                     void *arg)
  {
    rtps::Reader *const reader = sub_ptr;
    if (reader == nullptr) return false;
    return registerQosEventCallback(
        cb, arg, [reader](void (*callback)(void *), void *callbackArg) {
          reader->setLivelinessLostCallback(callback, callbackArg);
        });
  }

  bool register_subscriber_liveliness_recovered_callback(void (*cb)(void *),
                                                          void *arg)
  {
    rtps::Reader *const reader = sub_ptr;
    if (reader == nullptr) return false;
    return registerQosEventCallback(
        cb, arg, [reader](void (*callback)(void *), void *callbackArg) {
          reader->setLivelinessRecoveredCallback(callback, callbackArg);
        });
  }

  /* implementation for mros2-mbed */
#ifdef __MBED__
  int setIPAddrRTPS(std::array<uint8_t, 4> ipaddr)
  {
    /* check whether IP address has been obtained */
    if (!(ipaddr[0] + ipaddr[1] + ipaddr[2] + ipaddr[3]))
    {
      MROS2_ERROR("IP address has not been obtained!");
      return 0;
    }

    rtps::Config::IP_ADDRESS = ipaddr;
    MROS2_DEBUG("[MROS2LIB] set \"%d.%d.%d.%d\" for RTPS communication",
                rtps::Config::IP_ADDRESS[0], rtps::Config::IP_ADDRESS[1], rtps::Config::IP_ADDRESS[2], rtps::Config::IP_ADDRESS[3]);

    return 1;
  }
#endif /* __MBED__ */

} /* namespace mros2 */

/* implementation for mros2-esp32 */
#ifndef __MBED__
extern "C" int mros2_setIPAddrRTPS(uint32_t ipaddr)
{
  /* check whether IP address has been obtained */
  if (!ipaddr)
  {
    MROS2_ERROR("IP address has not been obtained!");
    return 0;
  }

  std::array<uint8_t, 4> rtps_ipaddr;
  for (int i = 0; i < 4; i++)
    rtps_ipaddr[i] = ipaddr >> (i * 8);

  rtps::Config::IP_ADDRESS = rtps_ipaddr;
  MROS2_DEBUG("[MROS2LIB] set \"%d.%d.%d.%d\" for RTPS communication",
              rtps::Config::IP_ADDRESS[0], rtps::Config::IP_ADDRESS[1], rtps::Config::IP_ADDRESS[2], rtps::Config::IP_ADDRESS[3]);

  return 1;
}
#endif /* __MBED__ */

/*
 *  Declaration for embeddedRTPS participants
 */
void *networkSubDriverPtr;
void *networkPubDriverPtr;
void (*hbPubFuncPtr)(void *);
void (*hbSubFuncPtr)(void *);

extern "C" void callHbPubFunc(void *arg)
{
  if (hbPubFuncPtr != NULL && networkPubDriverPtr != NULL)
  {
    (*hbPubFuncPtr)(networkPubDriverPtr);
  }
}
extern "C" void callHbSubFunc(void *arg)
{
  if (hbSubFuncPtr != NULL && networkSubDriverPtr != NULL)
  {
    (*hbSubFuncPtr)(networkSubDriverPtr);
  }
}

void setTrue(void *args)
{
  *static_cast<std::atomic<bool> *>(args) = true;
}

namespace rtps
{
  namespace Config
  {
    std::array<uint8_t, 4> IP_ADDRESS;
  }
} /* namespace rtps */

/*
 * specialize template functions described in platform's workspace
 */
#include "templates.hpp"
