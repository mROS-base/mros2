#include <string>
#include <cstring>

namespace std_msgs
{
namespace msg
{
class UInt16
{
public:
  typedef std::pair<bool, uint32_t> FragCopyReturnType;

  std::string getTypeName();
  uint16_t data;
  uint32_t cntPub = 0;

  void copyToBuf(uint8_t *addrPtr)
  {
    memcpy(addrPtr, &data, 2);
    addrPtr += 2;
    cntPub += 2;
  }

  // Writes the bytes copyToBuf() writes, but checks the room left before
  // each write, so it never writes more than capacity bytes. Returns false
  // if the sample does not fit. publish() requires it.
  bool serializeRawTo(uint8_t *addrPtr, uint32_t capacity,
                      uint32_t &written) const
  {
    if (addrPtr == nullptr || capacity < 2)
    {
      return false;
    }
    memcpy(addrPtr, &data, 2);
    written = 2;
    return true;
  }

  void copyFromBuf(const uint8_t *addrPtr)
  {
    memcpy(&data, addrPtr, 2);
    addrPtr += 2;
  }

  // Bounded decoding: a payload shorter than the value is rejected instead
  // of read past its end.
  bool copyFromBuf(const uint8_t *addrPtr, uint32_t availableBytes)
  {
    if (addrPtr == nullptr || availableBytes < sizeof(data)) {
      return false;
    }
    memcpy(&data, addrPtr, sizeof(data));
    return true;
  }

  bool validateFromBuf(const uint8_t *addrPtr, uint32_t availableBytes) const
  {
    return addrPtr != nullptr && availableBytes >= sizeof(data);
  }

  void memAlign(uint8_t *addrPtr)
  {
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
    return;
  }

  uint32_t calcRawTotalSize()
  {
    return 2;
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
    // Nothing to be done because the message template
    // has own primitive types in it so that
    // this message type won't be used as a part of
    // fragmented messages.
    return {false, 0};
  }

private:
  static constexpr const char *type_name = "std_msgs::msg::dds_::UInt16";
};
}//namspace msg
}//namespace std_msgs

namespace message_traits
{

template<>
struct TypeName<std_msgs::msg::UInt16*> {
  static constexpr const char* value()
  {
    return "std_msgs::msg::dds_::UInt16_";
  }
};

}
