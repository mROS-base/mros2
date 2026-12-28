#include <algorithm>
#include <cstring>
#include <string>
#include "mros2/decode_allocation.h"
#include <type_traits>
#include <utility>
#include <vector>

namespace sensor_msgs
{
namespace msg
{
class Image
{
public:
  uint32_t cntPub = 0;
  uint32_t cntSub = 0;
  uint32_t idxSerialized = 0;

  typedef std::pair<bool, uint32_t> FragCopyReturnType;

  std::string getTypeName();
  int32_t  sec;
  uint32_t nanosec;
  std::string frame_id;
  uint32_t cntPub_frame_id = 0;
  uint32_t height;
  uint32_t width;
  std::string encoding;
  uint32_t cntPub_encoding = 0;
  uint8_t is_bigendian;
  uint32_t step;
  std::vector<uint8_t> data;
  uint32_t cntPub_data = 0;

  template <class T>
  uint32_t copyPrimToFragBufLocal(uint8_t*& addrPtr,
				  const uint32_t cntPub,
				  const uint32_t size,
				  const T& data)
  {
    uint32_t lenPad = (0 == (cntPub % sizeof(T))) ?
      0 : (sizeof(T) - (cntPub % sizeof(T))); //This won't work for float128.
    if (size < sizeof(T) + lenPad) {
      // There are no enough space.
      return 0;
    }
    // Put padding space
    for(int i = 0; i < lenPad; i++){
      *addrPtr = 0;
      addrPtr += 1;
    }
    // Store serialzed value.
    memcpy(addrPtr, &data, sizeof(T));
    addrPtr += sizeof(T);

    return sizeof(T) + lenPad;
  }

  template<class T>
  FragCopyReturnType copyArrayToFragBufLocal(uint8_t*& addrPtr,
					     const uint32_t size,
					     T& data,
					     uint32_t& cntPubMemberLocal)
  {
    const uint32_t pubDataSize =
      data.size() + (std::is_same<T, std::string>::value ? 1U : 0U);
    uint32_t cntLocalFrag = 0;

    if (cntPubMemberLocal < sizeof(uint32_t)) {
      if (size < sizeof(uint32_t)) {
        return {false, 0};
      }
      memcpy(addrPtr, &pubDataSize, sizeof(uint32_t));
      addrPtr += sizeof(uint32_t);
      cntPubMemberLocal += sizeof(uint32_t);
      cntLocalFrag += sizeof(uint32_t);
    }

    uint32_t cntFrag = (cntPubMemberLocal - sizeof(uint32_t));
    uint32_t tmp = std::min(pubDataSize - cntFrag, size - cntLocalFrag);
    if (0 < tmp) {
      // std::string::data() is null-terminated since C++11, so the
      // terminator counted in pubDataSize is copied as well.
      const uint8_t *source = reinterpret_cast<const uint8_t *>(data.data());
      memcpy(addrPtr, source + cntFrag, tmp);
      addrPtr += tmp;
      cntPubMemberLocal += tmp;
      cntLocalFrag += tmp;
    }

    return {(cntPubMemberLocal - sizeof(uint32_t)) >= pubDataSize, cntLocalFrag};
  }

  void resetCount()
  {
    cntPub = 0;
    cntSub = 0;
    cntPub_frame_id = 0;
    cntPub_encoding = 0;
    cntPub_data = 0;
    idxSerialized = 0;
    return;
  }

  uint32_t copyToBuf(uint8_t *addrPtr)
  {
    cntPub = 0;
    auto align = [&](uint32_t boundary)
    {
      while (cntPub % boundary != 0) {
        addrPtr[cntPub++] = 0;
      }
    };
    auto put = [&](const void *source, uint32_t length)
    {
      memcpy(addrPtr + cntPub, source, length);
      cntPub += length;
    };
    auto putString = [&](const std::string &value)
    {
      align(4);
      const uint32_t wireSize = value.size() + 1U;
      put(&wireSize, sizeof(wireSize));
      put(value.c_str(), wireSize);
    };

    align(4);
    put(&sec, sizeof(sec));
    put(&nanosec, sizeof(nanosec));
    putString(frame_id);
    align(4);
    put(&height, sizeof(height));
    put(&width, sizeof(width));
    putString(encoding);
    put(&is_bigendian, sizeof(is_bigendian));
    align(4);
    put(&step, sizeof(step));
    align(4);
    const uint32_t dataSize = data.size();
    put(&dataSize, sizeof(dataSize));
    if (dataSize > 0) {
      put(data.data(), dataSize);
    }
    return cntPub;
  }

  // Writes the bytes copyToBuf() writes, but checks the room left before
  // each write, so it never writes more than capacity bytes. Returns false
  // if the sample does not fit. publish() requires it.
  bool serializeRawTo(uint8_t *addrPtr, uint32_t capacity,
                      uint32_t &written) const
  {
    if (addrPtr == nullptr)
    {
      return false;
    }
    uint32_t offset = 0;
    // offset never exceeds capacity, so capacity - offset is the room left.
    auto align = [&](uint32_t boundary) -> bool
    {
      const uint32_t padding = (boundary - offset % boundary) % boundary;
      if (padding > capacity - offset)
      {
        return false;
      }
      memset(addrPtr + offset, 0, padding);
      offset += padding;
      return true;
    };
    auto put = [&](const void *source, uint32_t length) -> bool
    {
      if (length > capacity - offset)
      {
        return false;
      }
      if (length > 0)
      {
        memcpy(addrPtr + offset, source, length);
      }
      offset += length;
      return true;
    };
    // A length must fit the 32-bit CDR length field.
    auto fitsLength = [](uint64_t length) -> bool
    {
      return length < 0xFFFFFFFFULL;
    };
    auto putString = [&](const std::string &value) -> bool
    {
      if (!fitsLength(value.size()))
      {
        return false;
      }
      const uint32_t wireSize = static_cast<uint32_t>(value.size()) + 1U;
      return align(4) && put(&wireSize, sizeof(wireSize)) &&
             put(value.c_str(), wireSize);
    };

    if (!fitsLength(data.size()))
    {
      return false;
    }
    const uint32_t dataSize = static_cast<uint32_t>(data.size());
    if (!align(4) || !put(&sec, sizeof(sec)) ||
        !put(&nanosec, sizeof(nanosec)) || !putString(frame_id) ||
        !align(4) || !put(&height, sizeof(height)) ||
        !put(&width, sizeof(width)) || !putString(encoding) ||
        !put(&is_bigendian, sizeof(is_bigendian)) || !align(4) ||
        !put(&step, sizeof(step)) || !align(4) ||
        !put(&dataSize, sizeof(dataSize)) || !put(data.data(), dataSize))
    {
      return false;
    }
    written = offset;
    return true;
  }

  // Preserved only as a readable record of the pre-hardening generator output.
  uint32_t copyToBufLegacy(uint8_t *addrPtr)
  {
    uint32_t tmpPub = 0;
    uint32_t arraySize;
    uint32_t stringSize;


    if (cntPub%4 >0){
      for(int i=0; i<(4-(cntPub%4)) ; i++){
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4-(cntPub%4);
    }

    memcpy(addrPtr,&sec,4);
    addrPtr += 4;
    cntPub += 4;

    memcpy(addrPtr,&nanosec,4);
    addrPtr += 4;
    cntPub += 4;

    stringSize = frame_id.size();
    memcpy(addrPtr,&stringSize,4);
    addrPtr += 4;
    cntPub += 4;
    memcpy(addrPtr,frame_id.c_str(),stringSize);
    addrPtr += stringSize;
    cntPub += stringSize;





    if (cntPub%4 > 0){
      for(int i=0; i<(4-(cntPub%4)) ; i++){
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4-(cntPub%4);
    }

    memcpy(addrPtr,&height
,4);
    addrPtr += 4;
    cntPub += 4;





    if (cntPub%4 > 0){
      for(int i=0; i<(4-(cntPub%4)) ; i++){
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4-(cntPub%4);
    }

    memcpy(addrPtr,&width
,4);
    addrPtr += 4;
    cntPub += 4;




    if (cntPub%4 >0){
      for(int i=0; i<(4-(cntPub%4)) ; i++){
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4-(cntPub%4);
    }
    stringSize = encoding
.size();
    memcpy(addrPtr,&stringSize,4);
    addrPtr += 4;
    cntPub += 4;
    memcpy(addrPtr,encoding
.c_str(),stringSize);
    addrPtr += stringSize;
    cntPub += stringSize;





    memcpy(addrPtr,&is_bigendian
,1);
    addrPtr += 1;
    cntPub += 1;





    if (cntPub%4 > 0){
      for(int i=0; i<(4-(cntPub%4)) ; i++){
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4-(cntPub%4);
    }

    memcpy(addrPtr,&step
,4);
    addrPtr += 4;
    cntPub += 4;




    {
    if (cntPub%4 >0){
      for(int i=0; i<(4-(cntPub%4)) ; i++){
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4-(cntPub%4);
    }
    arraySize = data
.size();
    memcpy(addrPtr,&arraySize,4);
    addrPtr += 4;
    cntPub += 4;




    const uint8_t* ptr = data
.data();

    for(int i=0; i<arraySize ; i++){
      memcpy(addrPtr, &(ptr[i]),4);
      addrPtr += 4;
      cntPub += 4;
    }

    }



    return cntPub;
  }

  uint32_t copyFromBufLegacy(const uint8_t *addrPtr) {
    uint32_t tmpSub = 0;
    uint32_t arraySize;
    uint32_t stringSize;



    if (cntSub%4 >0){
      for(int i=0; i<(4-(cntSub%4)) ; i++){
        addrPtr += 1;
      }
      cntSub += 4-(cntSub%4);
    }
    memcpy(&sec,addrPtr,4);
    addrPtr += 4;
    cntSub += 4;

    memcpy(&nanosec,addrPtr,4);
    addrPtr += 4;
    cntSub += 4;

    memcpy(&stringSize, addrPtr, 4);
    addrPtr += 4;
    cntSub += 4;
    frame_id.resize(stringSize);
    memcpy(&frame_id[0],addrPtr,stringSize);
    addrPtr += stringSize;
    cntSub += stringSize;





    if (cntSub%4 > 0){
      for(int i=0; i<(4-(cntSub%4)) ; i++){
        addrPtr += 1;
      }
      cntSub += 4-(cntSub%4);
    }

    memcpy(&height
,addrPtr,4);
    addrPtr += 4;
    cntSub += 4;




    if (cntSub%4 > 0){
      for(int i=0; i<(4-(cntSub%4)) ; i++){
        addrPtr += 1;
      }
      cntSub += 4-(cntSub%4);
    }

    memcpy(&width
,addrPtr,4);
    addrPtr += 4;
    cntSub += 4;



    if (cntSub%4 >0){
      for(int i=0; i<(4-(cntSub%4)) ; i++){
        addrPtr += 1;
      }
      cntSub += 4-(cntSub%4);
    }
    memcpy(&stringSize, addrPtr, 4);
    addrPtr += 4;
    cntSub += 4;
    encoding
.resize(stringSize);
    memcpy(&encoding
[0],addrPtr,stringSize);
    addrPtr += stringSize;
    cntSub += stringSize;





    memcpy(&is_bigendian
,addrPtr,1);
    addrPtr += 1;
    cntSub += 1;




    if (cntSub%4 > 0){
      for(int i=0; i<(4-(cntSub%4)) ; i++){
        addrPtr += 1;
      }
      cntSub += 4-(cntSub%4);
    }

    memcpy(&step
,addrPtr,4);
    addrPtr += 4;
    cntSub += 4;



    {
    if (cntSub%4 >0){
      for(int i=0; i<(4-(cntSub%4)) ; i++){
        addrPtr += 1;
      }
      cntSub += 4-(cntSub%4);
    }
    memcpy(&arraySize,addrPtr,4);
    addrPtr += 4;
    cntSub += 4;



    data
.reserve(arraySize);


    for(int i=0;i<arraySize;i++){
      uint32_t buf;
      memcpy(&buf,addrPtr,4);
      data
.push_back(buf);
      addrPtr += 4;
      cntSub += 4;
    }

    }



    return cntSub;
  }

  bool boundedSizeFromBuf(
      const uint8_t *addrPtr, uint32_t availableBytes,
      uint32_t &consumedBytes) const
  {
    if (addrPtr == nullptr) {
      return false;
    }
    uint32_t offset = 0;
    auto align = [&](uint32_t boundary) -> bool
    {
      const uint32_t remainder = offset % boundary;
      const uint32_t padding = remainder == 0 ? 0 : boundary - remainder;
      if (offset > availableBytes || padding > availableBytes - offset) {
        return false;
      }
      offset += padding;
      return true;
    };
    auto skip = [&](uint32_t length) -> bool
    {
      if (offset > availableBytes || length > availableBytes - offset) {
        return false;
      }
      offset += length;
      return true;
    };
    auto readU32 = [&](uint32_t &value) -> bool
    {
      if (offset > availableBytes ||
          sizeof(value) > availableBytes - offset) {
        return false;
      }
      memcpy(&value, addrPtr + offset, sizeof(value));
      offset += sizeof(value);
      return true;
    };
    auto scanString = [&]() -> bool
    {
      uint32_t wireSize = 0;
      return align(4) && readU32(wireSize) && skip(wireSize);
    };

    if (!align(4) || !skip(8) || !scanString() ||
        !align(4) || !skip(8) || !scanString() ||
        !skip(1) || !align(4) || !skip(4) || !align(4)) {
      return false;
    }
    uint32_t dataSize = 0;
    if (!readU32(dataSize) || !skip(dataSize)) {
      return false;
    }
    consumedBytes = offset;
    return true;
  }

  bool validateFromBuf(
      const uint8_t *addrPtr, uint32_t availableBytes) const
  {
    uint32_t consumedBytes = 0;
    return boundedSizeFromBuf(addrPtr, availableBytes, consumedBytes);
  }

  bool copyFromBuf(const uint8_t *addrPtr, uint32_t availableBytes)
  {
    uint32_t consumedBytes = 0;
    if (!boundedSizeFromBuf(addrPtr, availableBytes, consumedBytes)) {
      return false;
    }
    Image decoded;
    uint32_t offset = 0;
    auto align = [&](uint32_t boundary)
    {
      const uint32_t remainder = offset % boundary;
      offset += remainder == 0 ? 0 : boundary - remainder;
    };
    auto get = [&](void *destination, uint32_t length)
    {
      memcpy(destination, addrPtr + offset, length);
      offset += length;
    };
    auto getString = [&](std::string &destination) -> bool
    {
      align(4);
      uint32_t wireSize = 0;
      get(&wireSize, sizeof(wireSize));
      const uint32_t applicationSize =
          wireSize > 0 && addrPtr[offset + wireSize - 1] == 0
              ? wireSize - 1
              : wireSize;
      if (!mros2::decode_can_allocate(
              static_cast<uint64_t>(applicationSize) + 1U)) {
        return false;
      }
      // Exactly applicationSize + 1 bytes: construct, then move: assign() would grow the string past n + 1.
      destination = std::string(
          reinterpret_cast<const char *>(addrPtr + offset),
          applicationSize);
      offset += wireSize;
      return true;
    };

    align(4);
    get(&decoded.sec, sizeof(decoded.sec));
    get(&decoded.nanosec, sizeof(decoded.nanosec));
    if (!getString(decoded.frame_id)) {
      return false;
    }
    align(4);
    get(&decoded.height, sizeof(decoded.height));
    get(&decoded.width, sizeof(decoded.width));
    if (!getString(decoded.encoding)) {
      return false;
    }
    get(&decoded.is_bigendian, sizeof(decoded.is_bigendian));
    align(4);
    get(&decoded.step, sizeof(decoded.step));
    align(4);
    uint32_t dataSize = 0;
    get(&dataSize, sizeof(dataSize));
    if (!mros2::decode_can_allocate(dataSize)) {
      return false;
    }
    decoded.data.assign(addrPtr + offset, addrPtr + offset + dataSize);
    offset += dataSize;
    decoded.cntSub = consumedBytes;
    *this = std::move(decoded);
    return true;
  }

   void memAlign(uint8_t *addrPtr){
    if (cntPub%4 > 0){
      addrPtr += cntPub;
      for(int i=0; i<(4-(cntPub%4)) ; i++){
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4-(cntPub%4);
    }
    return;
  }

  uint32_t getTotalSize(){
    uint32_t tmpCntPub = cntPub;
    cntPub = 0;
    return tmpCntPub ;
  }

  uint32_t getPubCnt()
  {
    return cntPub;
  }

  uint32_t calcRawTotalSize()
  {
    uint32_t offset = 0;
    auto align = [&](uint32_t boundary)
    {
      const uint32_t remainder = offset % boundary;
      offset += remainder == 0 ? 0 : boundary - remainder;
    };
    align(4);
    offset += 8;
    align(4);
    offset += 4 + frame_id.size() + 1U;
    align(4);
    offset += 8;
    align(4);
    offset += 4 + encoding.size() + 1U;
    offset += 1;
    align(4);
    offset += 4;
    align(4);
    offset += 4 + data.size();
    return offset;
  }


  uint32_t calcTotalSize()
  {
    uint32_t tmp;
    tmp = 4 // CDR encoding version.
          + calcRawTotalSize();
    tmp += ( 0 == (tmp % 4) ? // Padding
	     0 : (4 - (tmp % 4)) );
    return tmp;
  }

  FragCopyReturnType  copyToFragBuf(uint8_t *addrPtr, uint32_t size)
  {
    uint32_t totalSize = calcRawTotalSize();
    uint32_t partSize = std::min((totalSize - cntPub), size);
    uint32_t cntLocal = 0;

    // sec
    if (1 > idxSerialized) {
      auto ret =
	copyPrimToFragBufLocal<int32_t>(addrPtr,
					cntPub,
					size - cntLocal,
					sec);
      if (0 == ret) {
	// ran out of the buffer.
	return {false, cntLocal};
      }
      idxSerialized ++;
      cntLocal += ret;
      cntPub += ret;
    }

    // nanosec
    if (2 > idxSerialized) {
      auto ret =
	copyPrimToFragBufLocal<uint32_t>(addrPtr,
					 cntPub,
					 size - cntLocal,
					 nanosec);
      if (0 == ret) {
	// ran out of the buffer.
	return {false, cntLocal};
      }
      idxSerialized ++;
      cntLocal += ret;
      cntPub += ret;
    }

    // frame_id
    if (3 > idxSerialized) {
      auto ret =
	copyArrayToFragBufLocal<std::string>(addrPtr,
					     size - cntLocal,
					     frame_id,
					     cntPub_frame_id);
      cntLocal += ret.second;
      cntPub += ret.second;
      if (false == ret.first) {
	// ran out of the buffer.
	return {false, cntLocal};
      } else {
	idxSerialized ++;
      }
    }

    // height
    if (4 > idxSerialized) {
      auto ret =
	copyPrimToFragBufLocal<uint32_t>(addrPtr,
					 cntPub,
					 size - cntLocal,
					 height);
      if (0 == ret) {
	// ran out of the buffer.
	return {false, cntLocal};
      }
      idxSerialized ++;
      cntLocal += ret;
      cntPub += ret;
    }

    // width
    if (5 > idxSerialized) {
      auto ret =
	copyPrimToFragBufLocal<uint32_t>(addrPtr,
					 cntPub,
					 size - cntLocal,
					 width);
      if (0 == ret) {
	// ran out of the buffer.
	return {false, cntLocal};
      }
      idxSerialized ++;
      cntLocal += ret;
      cntPub += ret;
    }

    // encoding
    if (6 > idxSerialized) {
      auto ret =
	copyArrayToFragBufLocal<std::string>(addrPtr,
					     size - cntLocal,
					     encoding,
					     cntPub_encoding);
      cntLocal += ret.second;
      cntPub += ret.second;
      if (false == ret.first) {
	// ran out of the buffer.
	return {false, cntLocal};
      } else {
	idxSerialized ++;
      }
    }

    // is_bigendian
    if (7 > idxSerialized) {
      auto ret =
	copyPrimToFragBufLocal<uint8_t>(addrPtr,
					 cntPub,
					 size - cntLocal,
					 is_bigendian);
      if (0 == ret) {
	// ran out of the buffer.
	return {false, cntLocal};
      }
      idxSerialized ++;
      cntLocal += ret;
      cntPub += ret;
    }

    // step
    if (8 > idxSerialized) {
      auto ret =
	copyPrimToFragBufLocal<uint32_t>(addrPtr,
					 cntPub,
					 size - cntLocal,
					 step);
      if (0 == ret) {
	// ran out of the buffer.
	return {false, cntLocal};
      }
      idxSerialized ++;
      cntLocal += ret;
      cntPub += ret;
    }

    // data
    if (9 > idxSerialized) {
      auto ret =
	copyArrayToFragBufLocal<std::vector<uint8_t>>(addrPtr,
						      size - cntLocal,
						      data,
						      cntPub_data);
      cntLocal += ret.second;
      cntPub += ret.second;
      if (false == ret.first) {
	// ran out of the buffer.
	return {false, cntLocal};
      } else {
	idxSerialized ++;
      }
    }

    return {cntPub >= calcRawTotalSize(), partSize};
  }

private:
  static constexpr const char *type_name = "std_sensor::msg::dds_::Image";
};
}//namspace msg
}//namespace sensor_msgs

namespace message_traits
{

template<>
struct TypeName<sensor_msgs::msg::Image*> {
  static constexpr const char* value()
  {
    return "sensor_msgs::msg::dds_::Image_";
  }
};

}
