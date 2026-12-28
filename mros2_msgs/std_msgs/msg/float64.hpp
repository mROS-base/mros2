#include <string>
#include <cstring>

namespace std_msgs
{
namespace msg
{
class Float64
{
public:
  typedef std::pair<bool, uint32_t> FragCopyReturnType;

  std::string getTypeName();
  double data;
  uint32_t cntPub = 0;

  void copyToBuf(uint8_t *addrPtr)
  {
    memcpy(addrPtr, &data, 8);
    addrPtr += 8;
    cntPub += 8;
  }

  // Writes the bytes copyToBuf() writes, but checks the room left before
  // each write, so it never writes more than capacity bytes. Returns false
  // if the sample does not fit. publish() requires it.
  bool serializeRawTo(uint8_t *addrPtr, uint32_t capacity,
                      uint32_t &written) const
  {
    if (addrPtr == nullptr || capacity < 8)
    {
      return false;
    }
    memcpy(addrPtr, &data, 8);
    written = 8;
    return true;
  }

  void copyFromBuf(const uint8_t *addrPtr)
  {
    memcpy(&data, addrPtr, 8);
    addrPtr += 8;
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
    return 8;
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
  static constexpr const char *type_name = "std_msgs::msg::dds_::Float64";
};
}//namspace msg
}//namespace std_msgs

namespace message_traits
{

template<>
struct TypeName<std_msgs::msg::Float64*> {
  static constexpr const char* value()
  {
    return "std_msgs::msg::dds_::Float64_";
  }
};

}
