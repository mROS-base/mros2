#ifndef MROS2_DECODE_ALLOCATION_H
#define MROS2_DECODE_ALLOCATION_H

#include <cstddef>
#include <cstdint>

// The size of the largest block the heap can allocate now. mros2 defines a
// weak version that returns SIZE_MAX (no limit); a platform that can query its
// heap defines its own.
extern "C" size_t mros2_platform_largest_free_block(void);

// Allocator bookkeeping and alignment, added to every request: ESP-IDF's heap
// adds 4 to 8 bytes per block, more with heap poisoning.
#ifndef MROS2_DECODE_ALLOCATION_OVERHEAD
#define MROS2_DECODE_ALLOCATION_OVERHEAD 32
#endif

namespace mros2
{

  // A message decoder (copyFromBuf(addrPtr, availableBytes)) calls
  // decode_can_allocate() before each allocation it makes: a string, a
  // sequence, a sequence of nested messages. If it returns false, the decoder
  // returns false without allocating, and the subscription drops the sample
  // and reports it. Without this, a failed allocation aborts on a target built
  // without C++ exceptions (ESP-IDF's default).
  //
  // Querying the heap takes about 120 us on an ESP32-S3 at 160 MHz, so a
  // subscription asks once per sample (DecodeBudgetScope) and the decoder
  // spends from that: each allocation is cut from one free block and leaves
  // the rest of that block free, so after allocations of U bytes in all, a
  // block of at least (largest at the start) - U is still free. This is
  // conservative: a sample whose blocks would fit only in different free
  // blocks is refused. Another task can still allocate between the query and
  // the decoder's allocation; nothing here can rule that out.
  //
  // Decoding runs on the one reader thread (THREAD_POOL_NUM_READERS = 1), so
  // the budget is not synchronized.
  struct DecodeBudget
  {
    bool active = false;
    bool known = false;
    uint64_t available = 0;
    uint64_t used = 0;
    uint64_t refused = 0; // the last refused request, 0 if none
  };

  inline DecodeBudget &decodeBudget()
  {
    static DecodeBudget budget;
    return budget;
  }

  inline bool decode_can_allocate(uint64_t bytes)
  {
    if (bytes == 0)
    {
      return true;
    }
    DecodeBudget &budget = decodeBudget();
    const uint64_t need = bytes + MROS2_DECODE_ALLOCATION_OVERHEAD;
    if (!budget.active)
    {
      // A decoder called outside a subscription: ask for this block alone.
      if (need <= mros2_platform_largest_free_block())
      {
        return true;
      }
      budget.refused = bytes;
      return false;
    }
    if (!budget.known)
    {
      budget.available = mros2_platform_largest_free_block();
      budget.known = true;
    }
    if (budget.used > budget.available ||
        need > budget.available - budget.used)
    {
      budget.refused = bytes;
      return false;
    }
    budget.used += need;
    return true;
  }

  // Opens the budget for one sample; the heap is queried at the first
  // allocation, so a message type that allocates nothing does not query it.
  class DecodeBudgetScope
  {
  public:
    DecodeBudgetScope()
    {
      DecodeBudget &budget = decodeBudget();
      budget = DecodeBudget{};
      budget.active = true;
    }
    ~DecodeBudgetScope() { decodeBudget().active = false; }
    DecodeBudgetScope(const DecodeBudgetScope &) = delete;
    DecodeBudgetScope &operator=(const DecodeBudgetScope &) = delete;

    // The request that was refused, 0 if none.
    uint64_t refused() const { return decodeBudget().refused; }
  };

} // namespace mros2

#endif // MROS2_DECODE_ALLOCATION_H
