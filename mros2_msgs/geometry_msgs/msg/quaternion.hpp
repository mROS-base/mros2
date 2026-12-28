#ifndef _GEOMETRY_MSGS_MSG_QUATERNION_H
#define _GEOMETRY_MSGS_MSG_QUATERNION_H

#include <iostream>
#include <string>
#include <cstring>

using namespace std;

namespace geometry_msgs
{
namespace msg
{
class Quaternion
{
public:
  uint32_t cntPub = 0;
  uint32_t cntSub = 0;
  uint32_t idxSerialized = 0;

  typedef std::pair<bool, uint32_t> FragCopyReturnType;

  template <class T>
  uint32_t copyPrimToFragBufLocal(uint8_t *&addrPtr,
                                  const uint32_t cntPub,
                                  const uint32_t size,
                                  const T &data)
  {
    uint32_t lenPad = (0 == (cntPub % sizeof(T))) ? 0 : (sizeof(T) - (cntPub % sizeof(T))); // this doesn't get along with float128.
    if (size < sizeof(T))
    {
      // There are no enough space.
      return 0;
    }
    // Put padding space
    for (int i = 0; i < lenPad; i++)
    {
      *addrPtr = 0;
      addrPtr += 1;
    }
    // Store serialzed value.
    memcpy(addrPtr, &data, sizeof(T));
    addrPtr += sizeof(T);

    return sizeof(T) + lenPad;
  }

  template <class T>
  FragCopyReturnType copyArrayToFragBufLocal(uint8_t *&addrPtr,
                                             const uint32_t size,
                                             T &data,
                                             uint32_t &cntPubMemberLocal)
  {
    uint32_t pubDataSize = data.size();
    uint32_t cntLocalFrag = 0;

    if (cntPubMemberLocal < sizeof(uint32_t))
    {
      if (size < sizeof(uint32_t))
      {
        return {false, 0};
      }
      memcpy(addrPtr, &pubDataSize, sizeof(uint32_t));
      addrPtr += sizeof(uint32_t);
      cntPubMemberLocal += sizeof(uint32_t);
      cntLocalFrag += sizeof(uint32_t);
    }

    uint32_t cntFrag = (cntPubMemberLocal - sizeof(uint32_t)); // cntPubMemberLocal > 4 here
    uint32_t tmp = std::min(pubDataSize - cntFrag, size - cntLocalFrag);
    if (0 < tmp)
    {
      memcpy(addrPtr, data.data() + cntFrag, tmp);
      addrPtr += tmp;
      cntPubMemberLocal += tmp;
      cntLocalFrag += tmp;
    }

    return {(cntPubMemberLocal - sizeof(uint32_t)) >= pubDataSize, cntLocalFrag};
  }


  double x;

  double y;

  double z;

  double w;


  uint32_t copyToBuf(uint8_t *addrPtr)
  {
    uint32_t tmpPub = 0;
    uint32_t arraySize;
    uint32_t stringSize;

    {


    if (cntPub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntPub % 8)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 8 - (cntPub % 8);
    }

    memcpy(addrPtr, &x, 8);
    addrPtr += 8;
    cntPub += 8;


    }

    {


    if (cntPub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntPub % 8)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 8 - (cntPub % 8);
    }

    memcpy(addrPtr, &y, 8);
    addrPtr += 8;
    cntPub += 8;


    }

    {


    if (cntPub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntPub % 8)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 8 - (cntPub % 8);
    }

    memcpy(addrPtr, &z, 8);
    addrPtr += 8;
    cntPub += 8;


    }

    {


    if (cntPub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntPub % 8)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 8 - (cntPub % 8);
    }

    memcpy(addrPtr, &w, 8);
    addrPtr += 8;
    cntPub += 8;


    }


    return cntPub;
  }

  // Writes the bytes copyToBuf() writes, but checks the room left before
  // each write, so it never writes more than wireCapacity bytes. Returns
  // false if the sample does not fit. publish() requires it.
  // Locals are camelCase and fields are reached through this->, so a field
  // name (ROS 2 field names are lower case) never hides one or the other.
  bool serializeRawTo(uint8_t *wireBuffer, uint32_t wireCapacity,
                      uint32_t &wireWritten) const
  {
    if (wireBuffer == nullptr)
    {
      return false;
    }
    uint32_t wireOffset = 0;
    // wireOffset never exceeds wireCapacity, so their difference is the
    // room left.
    auto alignTo = [&](uint32_t alignBoundary) -> bool
    {
      const uint32_t padBytes = (alignBoundary - wireOffset % alignBoundary) %
                              alignBoundary;
      if (padBytes > wireCapacity - wireOffset)
      {
        return false;
      }
      memset(wireBuffer + wireOffset, 0, padBytes);
      wireOffset += padBytes;
      return true;
    };
    auto putBytes = [&](const void *sourceBytes, uint64_t byteCount) -> bool
    {
      if (byteCount > wireCapacity - wireOffset)
      {
        return false;
      }
      if (byteCount > 0)
      {
        memcpy(wireBuffer + wireOffset, sourceBytes,
               static_cast<size_t>(byteCount));
      }
      wireOffset += static_cast<uint32_t>(byteCount);
      return true;
    };
    // A length must fit the 32-bit CDR length field.
    auto fitsLength = [](uint64_t byteCount) -> bool
    {
      return byteCount < 0xFFFFFFFFULL;
    };
    // A message made only of nested messages uses none of these.
    (void)alignTo;
    (void)putBytes;
    (void)fitsLength;



    if (!alignTo(8) || !putBytes(&this->x, 8))
    {
      return false;
    }



    if (!alignTo(8) || !putBytes(&this->y, 8))
    {
      return false;
    }



    if (!alignTo(8) || !putBytes(&this->z, 8))
    {
      return false;
    }



    if (!alignTo(8) || !putBytes(&this->w, 8))
    {
      return false;
    }



    wireWritten = wireOffset;
    return true;
  }

  uint32_t copyFromBuf(const uint8_t *addrPtr)
  {
    uint32_t tmpSub = 0;
    uint32_t arraySize;
    uint32_t stringSize;




    if (cntSub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntSub % 8)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 8 - (cntSub % 8);
    }

    memcpy(&x, addrPtr, 8);
    addrPtr += 8;
    cntSub += 8;




    if (cntSub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntSub % 8)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 8 - (cntSub % 8);
    }

    memcpy(&y, addrPtr, 8);
    addrPtr += 8;
    cntSub += 8;




    if (cntSub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntSub % 8)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 8 - (cntSub % 8);
    }

    memcpy(&z, addrPtr, 8);
    addrPtr += 8;
    cntSub += 8;




    if (cntSub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntSub % 8)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 8 - (cntSub % 8);
    }

    memcpy(&w, addrPtr, 8);
    addrPtr += 8;
    cntSub += 8;



    return cntSub;
  }

  bool copyFromBuf(const uint8_t *addrPtr, uint32_t availableBytes)
  {
    if (addrPtr == nullptr)
    {
      return false;
    }
    Quaternion decoded;
    uint32_t offset = 0;
    auto align = [&](uint32_t boundary) -> bool
    {
      const uint32_t remainder = offset % boundary;
      const uint32_t padding = remainder == 0 ? 0 : boundary - remainder;
      if (padding > availableBytes - offset)
      {
        return false;
      }
      offset += padding;
      return true;
    };
    auto take = [&](void *destination, uint32_t length) -> bool
    {
      if (offset > availableBytes || length > availableBytes - offset)
      {
        return false;
      }
      if (length > 0)
      {
        memcpy(destination, addrPtr + offset, length);
      }
      offset += length;
      return true;
    };



    if (!align(8) ||
        !take(&decoded.x, 8))
    {
      return false;
    }



    if (!align(8) ||
        !take(&decoded.y, 8))
    {
      return false;
    }



    if (!align(8) ||
        !take(&decoded.z, 8))
    {
      return false;
    }



    if (!align(8) ||
        !take(&decoded.w, 8))
    {
      return false;
    }



    decoded.cntSub = offset;
    *this = std::move(decoded);
    return true;
  }

  bool boundedSizeFromBuf(
      const uint8_t *addrPtr, uint32_t availableBytes,
      uint32_t &consumedBytes) const
  {
    if (addrPtr == nullptr)
    {
      return false;
    }
    uint32_t offset = 0;
    auto align = [&](uint32_t boundary) -> bool
    {
      const uint32_t remainder = offset % boundary;
      const uint32_t padding = remainder == 0 ? 0 : boundary - remainder;
      if (padding > availableBytes - offset)
      {
        return false;
      }
      offset += padding;
      return true;
    };
    auto skip = [&](uint64_t length) -> bool
    {
      if (offset > availableBytes || length > availableBytes - offset)
      {
        return false;
      }
      offset += static_cast<uint32_t>(length);
      return true;
    };
    auto readU32 = [&](uint32_t &value) -> bool
    {
      if (offset > availableBytes ||
          sizeof(value) > availableBytes - offset)
      {
        return false;
      }
      memcpy(&value, addrPtr + offset, sizeof(value));
      offset += sizeof(value);
      return true;
    };



    if (!align(8) || !skip(8))
    {
      return false;
    }



    if (!align(8) || !skip(8))
    {
      return false;
    }



    if (!align(8) || !skip(8))
    {
      return false;
    }



    if (!align(8) || !skip(8))
    {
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

  // Returns the number of bytes copyToBuf() writes, without the final
  // padding. publish() uses it to choose between its 100-byte inline buffer
  // and a buffer of exactly this size, so it must follow copyToBuf() field
  // by field.
  uint32_t calcRawTotalSize()
  {
    // Locals are camelCase and fields are reached through this->, so a field
    // name (ROS 2 field names are lower case) never hides one or the other.
    uint32_t rawSize = 0;
    auto alignRaw = [&rawSize](uint32_t alignBoundary)
    {
      rawSize += (alignBoundary - rawSize % alignBoundary) % alignBoundary;
    };
    (void)alignRaw;

    {


    alignRaw(8);

    rawSize += 8;

    }

    {


    alignRaw(8);

    rawSize += 8;

    }

    {


    alignRaw(8);

    rawSize += 8;

    }

    {


    alignRaw(8);

    rawSize += 8;

    }

    return rawSize;
  }

  uint32_t calcTotalSize()
  {
    uint32_t tmp;
    tmp = 4 + calcRawTotalSize();                  // CDR encoding version.
    tmp += (0 == (tmp % 4) ? 0 : (4 - (tmp % 4))); // Padding
    return tmp;
  }

  void resetCount()
  {
    cntPub = 0;
    cntSub = 0;
    idxSerialized = 0;
    // TODO: store template code here
    return;
  }

  FragCopyReturnType copyToFragBuf(uint8_t *addrPtr, uint32_t size)
  {
    // TODO: store template code here
    return {false, 0};
  }

private:
  static constexpr const char *type_name = "geometry_msgs::msg::dds_::Quaternion";
};
};
}

namespace message_traits
{
template<>
struct TypeName<geometry_msgs::msg::Quaternion*> {
  static constexpr const char* value()
  {
    return "geometry_msgs::msg::dds_::Quaternion_";
  }
};
}

#endif