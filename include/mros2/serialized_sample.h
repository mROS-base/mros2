#ifndef MROS2_SERIALIZED_SAMPLE_H
#define MROS2_SERIALIZED_SAMPLE_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include <utility>

// Allocation of the stream. On every target, std::malloc() returns nullptr
// when it fails. ::operator new(std::nothrow) does not: on ESP-IDF built
// without C++ exceptions (the default), a failed allocation aborts. Tests
// may define both macros, for example to make an allocation fail.
#ifndef MROS2_SERIALIZED_SAMPLE_MALLOC
#define MROS2_SERIALIZED_SAMPLE_MALLOC std::malloc
#endif
#ifndef MROS2_SERIALIZED_SAMPLE_FREE
#define MROS2_SERIALIZED_SAMPLE_FREE std::free
#endif

namespace mros2
{

// Holds the serialized CDR stream of a sample that is too large for the
// inline buffer in Publisher::publish(), starting with the encapsulation
// header. The writer keeps it until the sample leaves its history and reads
// it in fragments.
//
// The stream is written once, so every fragment except the last is full
// size, and the fragments together are exactly the stream. Its memory comes
// from MROS2_SERIALIZED_SAMPLE_MALLOC. If that fails, the sample is empty
// and publish() returns false, even on targets built without exceptions.
//
// Copies share the stream, because the writer copies its serializer
// callback. The reference count is atomic. The read position belongs to the
// writer, which reads one sample at a time.
class SerializedSample
{
public:
  SerializedSample() = default;

  SerializedSample(const SerializedSample &other) noexcept : m_block(other.m_block)
  {
    if (m_block != nullptr) {
      m_block->references.fetch_add(1, std::memory_order_relaxed);
    }
  }

  SerializedSample &operator=(const SerializedSample &other) noexcept
  {
    SerializedSample copy(other);
    std::swap(m_block, copy.m_block);
    return *this;
  }

  ~SerializedSample() { release(); }

  // Serializes message into a new stream of exactly serializedSize bytes
  // (calcTotalSize()). The result is empty if the memory cannot be allocated
  // or the message does not serialize to that size.
  template <class T>
  static SerializedSample serialize(T &message, uint32_t serializedSize)
  {
    SerializedSample sample = allocate(serializedSize);
    if (!sample.valid() || serializedSize < kEncapsulationSize) {
      return SerializedSample();
    }
    uint8_t *const stream = sample.m_block->bytes();
    // CDR little-endian encapsulation header.
    stream[0] = 0;
    stream[1] = 1;
    stream[2] = 0;
    stream[3] = 0;
    message.copyToBuf(stream + kEncapsulationSize);
    message.memAlign(stream + kEncapsulationSize);
    const uint32_t written = message.getTotalSize() + kEncapsulationSize;
    if (written != serializedSize) {
      return SerializedSample();
    }
    return sample;
  }

  bool valid() const { return m_block != nullptr; }

  uint32_t size() const { return m_block == nullptr ? 0 : m_block->size; }

  const uint8_t *data() const
  {
    return m_block == nullptr ? nullptr : m_block->bytes();
  }

  // Starts reading the stream from its first fragment again.
  void rewind()
  {
    if (m_block != nullptr) {
      m_block->readPosition = 0;
    }
  }

  // Returns the next fragment of at most fragmentSize bytes, or a fragment
  // of size 0 at the end of the stream.
  std::pair<uint8_t *, uint32_t> nextFragment(uint32_t fragmentSize)
  {
    if (m_block == nullptr || fragmentSize == 0 ||
        m_block->readPosition >= m_block->size) {
      return std::make_pair(static_cast<uint8_t *>(nullptr), 0U);
    }
    const uint32_t remaining = m_block->size - m_block->readPosition;
    const uint32_t length = remaining < fragmentSize ? remaining : fragmentSize;
    uint8_t *const fragment = m_block->bytes() + m_block->readPosition;
    m_block->readPosition += length;
    return std::make_pair(fragment, length);
  }

private:
  static constexpr uint32_t kEncapsulationSize = 4;

  struct Block
  {
    std::atomic<uint32_t> references{1};
    uint32_t size = 0;
    uint32_t readPosition = 0;

    uint8_t *bytes() { return reinterpret_cast<uint8_t *>(this + 1); }
    const uint8_t *bytes() const
    {
      return reinterpret_cast<const uint8_t *>(this + 1);
    }
  };

  static SerializedSample allocate(uint32_t size)
  {
    SerializedSample sample;
    void *const memory = MROS2_SERIALIZED_SAMPLE_MALLOC(
        sizeof(Block) + static_cast<std::size_t>(size));
    if (memory == nullptr) {
      return sample;
    }
    sample.m_block = new (memory) Block();
    sample.m_block->size = size;
    return sample;
  }

  void release()
  {
    if (m_block == nullptr) {
      return;
    }
    if (m_block->references.fetch_sub(1, std::memory_order_acq_rel) == 1) {
      m_block->~Block();
      MROS2_SERIALIZED_SAMPLE_FREE(static_cast<void *>(m_block));
    }
    m_block = nullptr;
  }

  Block *m_block = nullptr;
};

} // namespace mros2

#endif // MROS2_SERIALIZED_SAMPLE_H
