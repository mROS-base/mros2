#ifndef MROS2_CALLBACK_GATE_H
#define MROS2_CALLBACK_GATE_H

#include <atomic>
#include <cstdint>

namespace mros2
{

// Lets shutdown() stop every subscription callback and wait for the ones
// already running, so the application may release its callback state as soon
// as shutdown() returns.
//
// A callback runs only between a successful enter() and its leave(). close()
// stops new callbacks and returns once no callback is running, except those
// on the calling thread itself (shutdown() called from inside a callback),
// which it cannot wait for.
//
// enter() registers the callback before it checks that the gate is open, and
// close() closes the gate before it reads the count. With sequentially
// consistent atomics, either enter() sees the gate closed, or close() sees
// that callback and waits for it.
class CallbackGate
{
public:
  bool enter()
  {
    m_running.fetch_add(1);
    if (!m_open.load()) {
      m_running.fetch_sub(1);
      return false;
    }
    ++depth();
    return true;
  }

  void leave()
  {
    --depth();
    m_running.fetch_sub(1);
  }

  // sleepOneTick yields to the tasks being waited for.
  template <class Sleep>
  void close(Sleep sleepOneTick)
  {
    m_open.store(false);
    while (m_running.load() > depth()) {
      sleepOneTick();
    }
  }

  void open() { m_open.store(true); }

  bool isOpen() const { return m_open.load(); }

private:
  std::atomic<bool> m_open{true};
  std::atomic<uint32_t> m_running{0};
  // Number of callbacks running on the current thread. All gates share it;
  // mros2 has only one gate. A function-local thread_local needs no
  // out-of-line definition.
  static uint32_t &depth()
  {
    static thread_local uint32_t callbacksOnThisThread = 0;
    return callbacksOnThisThread;
  }
};

// RAII pairing of enter() and leave() for one callback.
class CallbackGateScope
{
public:
  explicit CallbackGateScope(CallbackGate &gate)
      : m_gate(gate), m_entered(gate.enter()) {}
  ~CallbackGateScope()
  {
    if (m_entered) {
      m_gate.leave();
    }
  }
  CallbackGateScope(const CallbackGateScope &) = delete;
  CallbackGateScope &operator=(const CallbackGateScope &) = delete;

  bool entered() const { return m_entered; }

private:
  CallbackGate &m_gate;
  const bool m_entered;
};

} // namespace mros2

#endif // MROS2_CALLBACK_GATE_H
