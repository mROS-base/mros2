#include <string>
#include <cstring>
#include "mros2/decode_allocation.h"

namespace std_msgs
{
namespace msg
{
class String
{
public:
  typedef std::pair<bool, uint32_t> FragCopyReturnType;

  std::string getTypeName();
  std::string data;
  uint32_t cntPub = 0;
  uint32_t pubSize;
  uint32_t subSize;

  void copyToBuf(uint8_t *addrPtr)
  {
    pubSize = data.size() + 1U;
    memcpy(addrPtr, &pubSize, 4);
    addrPtr += 4;
    cntPub += 4;
    memcpy(addrPtr, data.c_str(), pubSize);
    addrPtr += pubSize;
    cntPub += pubSize;
  }

  // Writes the bytes copyToBuf() writes, but checks the room left before
  // each write, so it never writes more than capacity bytes. Returns false
  // if the sample does not fit. publish() requires it.
  bool serializeRawTo(uint8_t *addrPtr, uint32_t capacity,
                      uint32_t &written) const
  {
    if (static_cast<uint64_t>(data.size()) >= 0xFFFFFFFFULL)
    {
      return false;
    }
    const uint32_t wireSize = static_cast<uint32_t>(data.size()) + 1U;
    if (addrPtr == nullptr || capacity < sizeof(wireSize) ||
        wireSize > capacity - sizeof(wireSize))
    {
      return false;
    }
    memcpy(addrPtr, &wireSize, sizeof(wireSize));
    memcpy(addrPtr + sizeof(wireSize), data.c_str(), wireSize);
    written = sizeof(wireSize) + wireSize;
    return true;
  }

  void copyFromBuf(const uint8_t *addrPtr)
  {
    memcpy(&subSize, addrPtr, 4);
    addrPtr += 4;
    const uint32_t applicationSize =
        subSize > 0 && addrPtr[subSize - 1] == 0 ? subSize - 1 : subSize;
    data.assign(reinterpret_cast<const char *>(addrPtr), applicationSize);
  }

  bool copyFromBuf(const uint8_t *addrPtr, uint32_t availableBytes)
  {
    if (addrPtr == nullptr || availableBytes < sizeof(subSize)) {
      return false;
    }
    uint32_t boundedSize = 0;
    memcpy(&boundedSize, addrPtr, sizeof(boundedSize));
    if (boundedSize > availableBytes - sizeof(boundedSize)) {
      return false;
    }
    const uint8_t *stringData = addrPtr + sizeof(boundedSize);
    const uint32_t applicationSize =
        boundedSize > 0 && stringData[boundedSize - 1] == 0
            ? boundedSize - 1
            : boundedSize;
    if (!mros2::decode_can_allocate(
            static_cast<uint64_t>(applicationSize) + 1U)) {
      return false;
    }
    // Exactly applicationSize + 1 bytes: construct, then move: assign() would grow the string past n + 1.
    data = std::string(
        reinterpret_cast<const char *>(stringData), applicationSize);
    subSize = boundedSize;
    return true;
  }

  bool validateFromBuf(
      const uint8_t *addrPtr, uint32_t availableBytes) const
  {
    if (addrPtr == nullptr || availableBytes < sizeof(uint32_t)) {
      return false;
    }
    uint32_t boundedSize = 0;
    memcpy(&boundedSize, addrPtr, sizeof(boundedSize));
    return boundedSize <= availableBytes - sizeof(boundedSize);
  }

  void memAlign(uint8_t *addrPtr)
  {
    if (cntPub % 4 > 0)
    {
      addrPtr += cntPub;
      for (uint32_t i = 0; i < (4 - (cntPub % 4)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4 - (cntPub % 4);
    }
    return;
  }

  uint32_t getTotalSize()
  {
    uint32_t tmpCntPub = cntPub;
    cntPub = 0;
    return tmpCntPub;
  }

  uint32_t getPubCnt()
  {
    return cntPub;
  }

  void resetCount()
  {
    cntPub = 0;
  }

  uint32_t calcRawTotalSize()
  {
    uint32_t tmp;
    tmp = sizeof(uint32_t) + data.size() + 1U;
    return tmp;
  }

  uint32_t calcTotalSize()
  {
    uint32_t tmp;
    tmp = 4 + calcRawTotalSize();                  // CDR encoding version.
    tmp += (0 == (tmp % 4) ? 0 : (4 - (tmp % 4))); // Padding
    return tmp;
  }

  FragCopyReturnType copyToFragBuf(uint8_t *addrPtr, uint32_t size)
  {
    uint32_t pubStrSize = data.size() + 1U;
    uint32_t cntLocalFrag = 0; // Countor of locallly fragmented data.

    if (cntPub < sizeof(uint32_t))
    {
      if (size < sizeof(uint32_t))
      {
        return {false, 0};
      }
      memcpy(addrPtr, &pubStrSize, sizeof(uint32_t));
      addrPtr += 4;
      cntPub += 4;
      cntLocalFrag += 4;
    }

    uint32_t cntFrag = (cntPub - sizeof(uint32_t));
    uint32_t tmp = std::min(pubStrSize - cntFrag,
                            size - cntLocalFrag);
    if (0 < tmp)
    {
      memcpy(addrPtr, data.c_str() + cntFrag, tmp);
      addrPtr += tmp;
      cntPub += tmp;
      cntLocalFrag += tmp;
    }

    return {(cntPub - sizeof(uint32_t)) >= pubStrSize, cntLocalFrag};
  }

private:
  static constexpr const char *type_name = "std_msgs::msg::dds_::String";
};
}//namspace msg
}//namespace std_msgs

namespace message_traits
{

template<>
struct TypeName<std_msgs::msg::String*> {
  static constexpr const char* value()
  {
    return "std_msgs::msg::dds_::String_";
  }
};

}
