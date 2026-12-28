#ifndef _{{msg.PKG}}_MSG_{{msg.NAME}}_H
#define _{{msg.PKG}}_MSG_{{msg.NAME}}_H

#include <iostream>
#include <string>
#include <cstring>
#include "mros2/decode_allocation.h"
{%- set ns = namespace(break=0) -%}
{%- for def_data in msg.def %}
{%- if def_data.isArray %}
{%- if def_data.boundedArray == 0 %}
{%- if ns.break == 0 %}
#include <vector>
{%- set ns.break = ns.break + 1 -%}
{%- endif %}
{%- endif %}
{%- endif %}
{%- endfor %}

{%- set ns = namespace(break=0) -%}
{%- for def_data in msg.def%}
{%- if def_data.boundedArray %}
{%- if ns.break == 0 %}
#include <array>
{%- set ns.break = ns.break + 1 -%}
{%- endif %}
{%- endif %}
{%- endfor %}

{%- for dependingFileName in msg.dependingFileNames%}
#include "{{dependingFileName}}"
{%- endfor%}

using namespace std;

namespace {{msg.pkg}}
{
namespace msg
{
class {{msg.name}}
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

  {%for def_data in msg.def %}
  {%if def_data.boundedArray %}std::array<{{def_data.cppType}}, {{def_data.boundedArray}}>{% elif def_data.isArray %}std::vector<{{def_data.cppType}}>{% elif def_data.cppType == "header" %}int32_t sec; uint32_t nanosec; string frame_id;{% else %}{{def_data.cppType}}{% endif %}{%if def_data.cppType != "header" %} {{def_data.typeName}};{%endif%}
  {% endfor %}

  uint32_t copyToBuf(uint8_t *addrPtr)
  {
    uint32_t tmpPub = 0;
    uint32_t arraySize;
    uint32_t stringSize;
    {%for def_data in msg.def %}
    {
    {% if def_data.isCustomType%}
    {% if def_data.isArray%}
    if (cntPub % 4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntPub % 4)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4 - (cntPub % 4);
    }
    arraySize = {{def_data.typeName}}.size();
    memcpy(addrPtr, &arraySize, 4);
    addrPtr += 4;
    cntPub += 4;

    for (int i = 0; i < arraySize; i++)
    {
      // Serialize each element from its own start, as calcRawTotalSize()
      // counts it. A count left over from an earlier publish would shift it.
      {{def_data.typeName}}[i].cntPub = 0;
      tmpPub = {{def_data.typeName}}[i].copyToBuf(addrPtr);
      cntPub += tmpPub;
      addrPtr += tmpPub;
    }

    {% else %}
    {{def_data.typeName}}.cntPub = 0;
    tmpPub = {{def_data.typeName}}.copyToBuf(addrPtr);
    cntPub += tmpPub;
    addrPtr += tmpPub;
    {% endif %}
    {% elif def_data.boundedArray%}
    {%if def_data.size==2%}
    if (cntPub % 4 > 0 && 2 <= (4 - (cntPub % 4)))
    {
      for (uint32_t i = 0; i < (4 - (cntPub % 4))-2; i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += (4 - (cntPub % 4)) - 2;
    } else if (cntPub % 4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntPub % 4)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4 - (cntPub % 4);
    }
    {% elif def_data.size==4 %}
    if (cntPub % 4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntPub % 4)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4 - (cntPub % 4);
    }
    {% elif def_data.size==8 %}
    if (cntPub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntPub % 8)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 8 - (cntPub % 8);
    }
    {% endif %}
    const {{def_data.cppType}} *ptr = {{def_data.typeName}}.data();
    for (int i = 0; i < {{def_data.boundedArray}}; i++)
    {
      memcpy(addrPtr, &(ptr[i]), {{def_data.size}});
      addrPtr += {{def_data.size}};
      cntPub += {{def_data.size}};
    }
    {% elif def_data.isArray %}
    if (cntPub % 4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntPub % 4)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4 - (cntPub % 4);
    }
    arraySize = {{def_data.typeName}}.size();
    memcpy(addrPtr, &arraySize, 4);
    addrPtr += 4;
    cntPub += 4;

    {% if def_data.size==8 %}
    if (cntPub % 8 > 0){
      for (uint32_t i = 0; i < (8 - (cntPub % 8)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 8 - (cntPub % 8);
    }
    {% endif %}

    {% if def_data.cppType == "string"%}
    const string *ptr = {{def_data.typeName}}.data();

    for (int i = 0; i < arraySize; i++)
    {
      if (cntPub % 4 > 0)
      {
        for (uint32_t j = 0; j < (4 - (cntPub % 4)); j++)
        {
          *addrPtr = 0;
          addrPtr += 1;
        }
        cntPub += 4 - (cntPub % 4);
      }
      // The CDR length counts the terminating NUL, which c_str() supplies.
      stringSize = (ptr[i]).size() + 1U;
      memcpy(addrPtr, &stringSize, 4);
      addrPtr += 4;
      cntPub += 4;
      memcpy(addrPtr, (ptr[i]).c_str(), stringSize);
      addrPtr += stringSize;
      cntPub += stringSize;
    }

    {% else %}
    const {{def_data.cppType}}* ptr = {{def_data.typeName}}.data();

    for (int i = 0; i < arraySize; i++){
      memcpy(addrPtr, &(ptr[i]),{{def_data.size}});
      addrPtr += {{def_data.size}};
      cntPub += {{def_data.size}};
    }
    {% endif %}
    {% elif def_data.cppType == "string"%}
    if (cntPub % 4 >0)
    {
      for (uint32_t i = 0; i < (4 - (cntPub % 4)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4 - (cntPub % 4);
    }
    // The CDR length counts the terminating NUL, which c_str() supplies.
    stringSize = {{def_data.typeName}}.size() + 1U;
    memcpy(addrPtr, &stringSize, 4);
    addrPtr += 4;
    cntPub += 4;
    memcpy(addrPtr, {{def_data.typeName}}.c_str(), stringSize);
    addrPtr += stringSize;
    cntPub += stringSize;

    {% elif def_data.cppType == "header"%}
    if (cntPub % 4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntPub % 4)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4 - (cntPub % 4);
    }

    memcpy(addrPtr, &sec, 4);
    addrPtr += 4;
    cntPub += 4;

    memcpy(addrPtr, &nanosec, 4);
    addrPtr += 4;
    cntPub += 4;

    // The CDR length counts the terminating NUL, which c_str() supplies.
    stringSize = frame_id.size() + 1U;
    memcpy(addrPtr, &stringSize, 4);
    addrPtr += 4;
    cntPub += 4;
    memcpy(addrPtr, frame_id.c_str(), stringSize);
    addrPtr += stringSize;
    cntPub += stringSize;

    {% else %}
    {%if def_data.size==2%}
    if (cntPub % 4 >0 && 2 <= (4 - (cntPub % 4)))
    {
      for (uint32_t i = 0; i < (4 - (cntPub % 4)) - 2; i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += (4 - (cntPub % 4)) - 2;
    }
    else if (cntPub % 4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntPub % 4)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4 - (cntPub % 4);
    }
    {% elif def_data.size==4 %}
    if (cntPub % 4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntPub % 4)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 4 - (cntPub % 4);
    }
    {% elif def_data.size==8 %}
    if (cntPub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntPub % 8)); i++)
      {
        *addrPtr = 0;
        addrPtr += 1;
      }
      cntPub += 8 - (cntPub % 8);
    }
    {% endif %}
    memcpy(addrPtr, &{{def_data.typeName}}, {{def_data.size}});
    addrPtr += {{def_data.size}};
    cntPub += {{def_data.size}};

    {% endif %}
    }
    {% endfor %}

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
    {%- set strings = namespace(found=false) %}
    {%- for def_data in msg.def %}
    {%- if def_data.cppType == "string" or def_data.cppType == "header" %}
    {%- set strings.found = true %}
    {%- endif %}
    {%- endfor %}
    {%- if strings.found %}
    // The CDR length counts the terminating NUL, which c_str() supplies.
    auto putString = [&](const string &textValue) -> bool
    {
      if (!fitsLength(textValue.size()))
      {
        return false;
      }
      const uint32_t wireSize = static_cast<uint32_t>(textValue.size()) + 1U;
      return alignTo(4) && putBytes(&wireSize, sizeof(wireSize)) &&
             putBytes(textValue.c_str(), wireSize);
    };
    {%- endif %}

    {% for def_data in msg.def %}
    {% if def_data.isCustomType %}
    {% if def_data.isArray %}
    {
      if (!fitsLength(this->{{def_data.typeName}}.size()))
      {
        return false;
      }
      const uint32_t itemCount =
          static_cast<uint32_t>(this->{{def_data.typeName}}.size());
      if (!alignTo(4) || !putBytes(&itemCount, sizeof(itemCount)))
      {
        return false;
      }
      for (const auto &nestedItem : this->{{def_data.typeName}})
      {
        uint32_t nestedBytes = 0;
        if (!nestedItem.serializeRawTo(wireBuffer + wireOffset,
                                       wireCapacity - wireOffset,
                                       nestedBytes) ||
            nestedBytes > wireCapacity - wireOffset)
        {
          return false;
        }
        wireOffset += nestedBytes;
      }
    }
    {% else %}
    {
      uint32_t nestedBytes = 0;
      if (!this->{{def_data.typeName}}.serializeRawTo(
              wireBuffer + wireOffset, wireCapacity - wireOffset,
              nestedBytes) ||
          nestedBytes > wireCapacity - wireOffset)
      {
        return false;
      }
      wireOffset += nestedBytes;
    }
    {% endif %}
    {% elif def_data.boundedArray %}
    if ({% if def_data.size > 1 %}!alignTo({{def_data.size}}) || {% endif %}!putBytes(this->{{def_data.typeName}}.data(),
            static_cast<uint64_t>({{def_data.boundedArray}}) * {{def_data.size}}))
    {
      return false;
    }
    {% elif def_data.isArray %}
    {
      if (!fitsLength(this->{{def_data.typeName}}.size()))
      {
        return false;
      }
      const uint32_t itemCount =
          static_cast<uint32_t>(this->{{def_data.typeName}}.size());
      if (!alignTo(4) || !putBytes(&itemCount, sizeof(itemCount)))
      {
        return false;
      }
      {% if def_data.cppType == "string" %}
      for (const auto &textItem : this->{{def_data.typeName}})
      {
        if (!putString(textItem))
        {
          return false;
        }
      }
      {% else %}
      if ({% if def_data.size == 8 %}!alignTo(8) || {% endif %}!putBytes(this->{{def_data.typeName}}.data(),
              static_cast<uint64_t>(itemCount) * {{def_data.size}}))
      {
        return false;
      }
      {% endif %}
    }
    {% elif def_data.cppType == "string" %}
    if (!putString(this->{{def_data.typeName}}))
    {
      return false;
    }
    {% elif def_data.cppType == "header" %}
    if (!alignTo(4) || !putBytes(&this->sec, sizeof(this->sec)) ||
        !putBytes(&this->nanosec, sizeof(this->nanosec)) ||
        !putString(this->frame_id))
    {
      return false;
    }
    {% else %}
    if ({% if def_data.size > 1 %}!alignTo({{def_data.size}}) || {% endif %}!putBytes(&this->{{def_data.typeName}}, {{def_data.size}}))
    {
      return false;
    }
    {% endif %}
    {% endfor %}

    wireWritten = wireOffset;
    return true;
  }

  uint32_t copyFromBuf(const uint8_t *addrPtr)
  {
    uint32_t tmpSub = 0;
    uint32_t arraySize;
    uint32_t stringSize;

    {% for def_data in msg.def %}
    {% if def_data.isCustomType%}
    {% if def_data.isArray %}
    if (cntSub % 4 >0)
    {
      for (uint32_t i = 0; i < (4 - (cntSub % 4)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 4 - (cntSub % 4);
    }
    memcpy(&arraySize, addrPtr, 4);
    addrPtr += 4;
    cntSub += 4;
    for (int i = 0; i < arraySize; i++)
    {
      {{def_data.cppType}} buf;
      tmpSub = buf.copyFromBuf(addrPtr);
      {{def_data.typeName}}.push_back(buf);
      addrPtr += tmpSub;
      cntSub += tmpSub;
    }
    {% else %}
    tmpSub = {{def_data.typeName}}.copyFromBuf(addrPtr);
    cntSub += tmpSub;
    addrPtr += tmpSub;
    {% endif %}

    {% elif def_data.boundedArray%}
    {%if def_data.size==2 %}
    if (cntSub % 4 > 0 and 2 <= (4 - (cntSub % 4)))
    {
      for (uint32_t i = 0; i < (4 - (cntSub % 4)) - {{def_data.size}}; i++)
      {
        addrPtr += 1;
      }
      cntSub += (4 - (cntSub % 4)) - {{def_data.size}};
    }
    else if (cntSub % 4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntSub % 4)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 4 - (cntSub % 4);
    }
    {% elif def_data.size==4 %}
    if (cntSub % 4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntSub % 4)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 4 - (cntSub % 4);
    }
    {% elif def_data.size==8 %}
    if (cntSub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntSub % 8)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 8 - (cntSub % 8);
    }
    {% endif %}
    for (int i = 0; i < {{def_data.boundedArray}}; i++)
    {
      {{def_data.cppType}} buf;
      memcpy(&buf, addrPtr, {{def_data.size}});
      {{def_data.typeName}}[i] = buf;
      addrPtr += {{def_data.size}};
      cntSub += {{def_data.size}};
    }
    {% elif def_data.isArray %}
    if (cntSub % 4 >0)
    {
      for (uint32_t i = 0; i < (4 - (cntSub % 4)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 4 - (cntSub % 4);
    }
    memcpy(&arraySize, addrPtr, 4);
    addrPtr += 4;
    cntSub += 4;

    {%if def_data.size==8 %}
    if (cntSub % 8 > 0){
      for (uint32_t i = 0; i < (8 - (cntSub % 8)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 8 - (cntSub % 8);
    }
    {% endif %}

    {{def_data.typeName}}.reserve(arraySize);

    {% if def_data.cppType == "string" %}
    for (int i = 0; i < arraySize; i++)
    {
      if (cntSub % 4 >0)
      {
        for (uint32_t j=0; j < (4 - (cntSub % 4)); j++)
        {
          addrPtr += 1;
        }
        cntSub += 4 - (cntSub % 4);
      }
      memcpy(&stringSize, addrPtr, 4);
      addrPtr += 4;
      cntSub += 4;
      // The application string omits the terminating NUL.
      string buf(reinterpret_cast<const char *>(addrPtr),
                 stringSize > 0 && addrPtr[stringSize - 1] == 0
                     ? stringSize - 1
                     : stringSize);
      {{def_data.typeName}}.push_back(buf);
      addrPtr += stringSize;
      cntSub += stringSize;
    }

    {% else %}
    for (int i = 0; i < arraySize; i++)
    {
      {{def_data.cppType}} buf;
      memcpy(&buf, addrPtr, {{def_data.size}});
      {{def_data.typeName}}.push_back(buf);
      addrPtr += {{def_data.size}};
      cntSub += {{def_data.size}};
    }
    {% endif %}
    {% elif def_data.cppType == "string"%}
    if (cntSub % 4 >0)
    {
      for (uint32_t i = 0; i < (4 - (cntSub % 4)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 4 - (cntSub % 4);
    }
    memcpy(&stringSize, addrPtr, 4);
    addrPtr += 4;
    cntSub += 4;
    // The application string omits the terminating NUL.
    {{def_data.typeName}}.assign(
        reinterpret_cast<const char *>(addrPtr),
        stringSize > 0 && addrPtr[stringSize - 1] == 0 ? stringSize - 1
                                                       : stringSize);
    addrPtr += stringSize;
    cntSub += stringSize;

    {% elif def_data.cppType == "header"%}
    if (cntSub%4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntSub % 4)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 4 - (cntSub % 4);
    }
    memcpy(&sec, addrPtr, 4);
    addrPtr += 4;
    cntSub += 4;

    memcpy(&nanosec, addrPtr, 4);
    addrPtr += 4;
    cntSub += 4;

    memcpy(&stringSize, addrPtr, 4);
    addrPtr += 4;
    cntSub += 4;
    // The application string omits the terminating NUL.
    frame_id.assign(
        reinterpret_cast<const char *>(addrPtr),
        stringSize > 0 && addrPtr[stringSize - 1] == 0 ? stringSize - 1
                                                       : stringSize);
    addrPtr += stringSize;
    cntSub += stringSize;

    {% else %}
    {%if def_data.size==2 %}
    if (cntSub%4 > 0 and 2 <= (4 - (cntSub % 4)))
    {
      for (uint32_t i = 0; i < (4 - (cntSub % 4)) - {{def_data.size}}; i++)
      {
        addrPtr += 1;
      }
      cntSub += (4 - (cntSub % 4)) - {{def_data.size}};
    }
    else if (cntSub % 4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntSub % 4)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 4 - (cntSub % 4);
    }
    {% elif def_data.size==4 %}
    if (cntSub % 4 > 0)
    {
      for (uint32_t i = 0; i < (4 - (cntSub % 4)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 4 - (cntSub % 4);
    }
    {% elif def_data.size==8 %}
    if (cntSub % 8 > 0)
    {
      for (uint32_t i = 0; i < (8 - (cntSub % 8)); i++)
      {
        addrPtr += 1;
      }
      cntSub += 8 - (cntSub % 8);
    }
    {% endif %}
    memcpy(&{{def_data.typeName}}, addrPtr, {{def_data.size}});
    addrPtr += {{def_data.size}};
    cntSub += {{def_data.size}};
    {% endif %}
    {% endfor %}

    return cntSub;
  }

  bool copyFromBuf(const uint8_t *addrPtr, uint32_t availableBytes)
  {
    if (addrPtr == nullptr)
    {
      return false;
    }
    {{msg.name}} decoded;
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
    {%- set strings = namespace(found=false) %}
    {%- for def_data in msg.def %}
    {%- if def_data.cppType == "string" or def_data.cppType == "header" %}
    {%- set strings.found = true %}
    {%- endif %}
    {%- endfor %}
    {%- if strings.found %}
    // CDR string lengths count the terminating NUL; the application string
    // does not include it.
    auto applicationStringSize = [](const uint8_t *chars,
                                    uint32_t wireSize) -> uint32_t
    {
      return wireSize > 0 && chars[wireSize - 1] == 0 ? wireSize - 1
                                                      : wireSize;
    };
    {%- endif %}

    {% for def_data in msg.def %}
    {% if def_data.isCustomType %}
    {% if def_data.isArray %}
    if (!align(4))
    {
      return false;
    }
    {
      uint32_t arraySize = 0;
      if (!take(&arraySize, sizeof(arraySize)) ||
          arraySize > availableBytes - offset)
      {
        return false;
      }
      {% if def_data.boundedArray %}
      if (arraySize != {{def_data.boundedArray}})
      {
        return false;
      }
      {% else %}
      decoded.{{def_data.typeName}}.clear();
      if (!mros2::decode_can_allocate(
              static_cast<uint64_t>(arraySize) *
              sizeof({{def_data.cppType}})))
      {
        return false;
      }
      decoded.{{def_data.typeName}}.reserve(arraySize);
      {% endif %}
      for (uint32_t index = 0; index < arraySize; ++index)
      {
        {{def_data.cppType}} element;
        if (!element.copyFromBuf(addrPtr + offset, availableBytes - offset) ||
            element.cntSub > availableBytes - offset)
        {
          return false;
        }
        offset += element.cntSub;
        {% if def_data.boundedArray %}
        decoded.{{def_data.typeName}}[index] = std::move(element);
        {% else %}
        decoded.{{def_data.typeName}}.push_back(std::move(element));
        {% endif %}
      }
    }
    {% else %}
    if (!decoded.{{def_data.typeName}}.copyFromBuf(
            addrPtr + offset, availableBytes - offset) ||
        decoded.{{def_data.typeName}}.cntSub > availableBytes - offset)
    {
      return false;
    }
    offset += decoded.{{def_data.typeName}}.cntSub;
    {% endif %}
    {% elif def_data.boundedArray %}
    if (!align({{def_data.size}}))
    {
      return false;
    }
    {
      const uint64_t byteCount =
          static_cast<uint64_t>({{def_data.boundedArray}}) *
          {{def_data.size}};
      if (byteCount > availableBytes - offset ||
          !take(decoded.{{def_data.typeName}}.data(),
                static_cast<uint32_t>(byteCount)))
      {
        return false;
      }
    }
    {% elif def_data.isArray %}
    if (!align(4))
    {
      return false;
    }
    {
      uint32_t arraySize = 0;
      if (!take(&arraySize, sizeof(arraySize)))
      {
        return false;
      }
      {% if def_data.cppType == "string" %}
      if (arraySize > availableBytes - offset)
      {
        return false;
      }
      decoded.{{def_data.typeName}}.clear();
      if (!mros2::decode_can_allocate(
              static_cast<uint64_t>(arraySize) * sizeof(std::string)))
      {
        return false;
      }
      decoded.{{def_data.typeName}}.reserve(arraySize);
      for (uint32_t index = 0; index < arraySize; ++index)
      {
        if (!align(4))
        {
          return false;
        }
        uint32_t stringSize = 0;
        if (!take(&stringSize, sizeof(stringSize)) ||
            stringSize > availableBytes - offset)
        {
          return false;
        }
        const uint32_t applicationSize =
            applicationStringSize(addrPtr + offset, stringSize);
        if (!mros2::decode_can_allocate(
                static_cast<uint64_t>(applicationSize) + 1U))
        {
          return false;
        }
        decoded.{{def_data.typeName}}.emplace_back(
            reinterpret_cast<const char *>(addrPtr + offset),
            applicationSize);
        offset += stringSize;
      }
      {% else %}
      if (!align({{def_data.size}}))
      {
        return false;
      }
      const uint64_t byteCount =
          static_cast<uint64_t>(arraySize) * {{def_data.size}};
      if (byteCount > availableBytes - offset ||
          !mros2::decode_can_allocate(byteCount))
      {
        return false;
      }
      decoded.{{def_data.typeName}}.resize(arraySize);
      if (!take(decoded.{{def_data.typeName}}.data(),
                static_cast<uint32_t>(byteCount)))
      {
        return false;
      }
      {% endif %}
    }
    {% elif def_data.cppType == "string" %}
    if (!align(4))
    {
      return false;
    }
    {
      uint32_t stringSize = 0;
      if (!take(&stringSize, sizeof(stringSize)) ||
          stringSize > availableBytes - offset)
      {
        return false;
      }
      const uint32_t applicationSize =
          applicationStringSize(addrPtr + offset, stringSize);
      if (!mros2::decode_can_allocate(
              static_cast<uint64_t>(applicationSize) + 1U))
      {
        return false;
      }
      // Exactly applicationSize + 1 bytes: construct, then move: assign() would grow the string past n + 1.
      decoded.{{def_data.typeName}} = std::string(
          reinterpret_cast<const char *>(addrPtr + offset),
          applicationSize);
      offset += stringSize;
    }
    {% elif def_data.cppType == "header" %}
    if (!align(4) ||
        !take(&decoded.sec, sizeof(decoded.sec)) ||
        !take(&decoded.nanosec, sizeof(decoded.nanosec)))
    {
      return false;
    }
    {
      uint32_t stringSize = 0;
      if (!take(&stringSize, sizeof(stringSize)) ||
          stringSize > availableBytes - offset)
      {
        return false;
      }
      const uint32_t applicationSize =
          applicationStringSize(addrPtr + offset, stringSize);
      if (!mros2::decode_can_allocate(
              static_cast<uint64_t>(applicationSize) + 1U))
      {
        return false;
      }
      decoded.frame_id = std::string(
          reinterpret_cast<const char *>(addrPtr + offset),
          applicationSize);
      offset += stringSize;
    }
    {% else %}
    if (!align({{def_data.size}}) ||
        !take(&decoded.{{def_data.typeName}}, {{def_data.size}}))
    {
      return false;
    }
    {% endif %}
    {% endfor %}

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

    {% for def_data in msg.def %}
    {% if def_data.isCustomType %}
    {% if def_data.isArray %}
    if (!align(4))
    {
      return false;
    }
    {
      uint32_t arraySize = 0;
      if (!readU32(arraySize) || arraySize > availableBytes - offset)
      {
        return false;
      }
      {% if def_data.boundedArray %}
      if (arraySize != {{def_data.boundedArray}})
      {
        return false;
      }
      {% endif %}
      for (uint32_t index = 0; index < arraySize; ++index)
      {
        {{def_data.cppType}} element;
        uint32_t elementBytes = 0;
        if (!element.boundedSizeFromBuf(
                addrPtr + offset, availableBytes - offset, elementBytes) ||
            !skip(elementBytes))
        {
          return false;
        }
      }
    }
    {% else %}
    {
      uint32_t nestedBytes = 0;
      if (!this->{{def_data.typeName}}.boundedSizeFromBuf(
              addrPtr + offset, availableBytes - offset, nestedBytes) ||
          !skip(nestedBytes))
      {
        return false;
      }
    }
    {% endif %}
    {% elif def_data.boundedArray %}
    if (!align({{def_data.size}}) ||
        !skip(static_cast<uint64_t>({{def_data.boundedArray}}) *
              {{def_data.size}}))
    {
      return false;
    }
    {% elif def_data.isArray %}
    if (!align(4))
    {
      return false;
    }
    {
      uint32_t arraySize = 0;
      if (!readU32(arraySize))
      {
        return false;
      }
      {% if def_data.cppType == "string" %}
      if (arraySize > availableBytes - offset)
      {
        return false;
      }
      for (uint32_t index = 0; index < arraySize; ++index)
      {
        uint32_t stringSize = 0;
        if (!align(4) || !readU32(stringSize) || !skip(stringSize))
        {
          return false;
        }
      }
      {% else %}
      if (!align({{def_data.size}}) ||
          !skip(static_cast<uint64_t>(arraySize) * {{def_data.size}}))
      {
        return false;
      }
      {% endif %}
    }
    {% elif def_data.cppType == "string" %}
    if (!align(4))
    {
      return false;
    }
    {
      uint32_t stringSize = 0;
      if (!readU32(stringSize) || !skip(stringSize))
      {
        return false;
      }
    }
    {% elif def_data.cppType == "header" %}
    if (!align(4) || !skip(8))
    {
      return false;
    }
    {
      uint32_t stringSize = 0;
      if (!readU32(stringSize) || !skip(stringSize))
      {
        return false;
      }
    }
    {% else %}
    if (!align({{def_data.size}}) || !skip({{def_data.size}}))
    {
      return false;
    }
    {% endif %}
    {% endfor %}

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
    {%for def_data in msg.def %}
    {
    {% if def_data.isCustomType %}
    {% if def_data.isArray %}
    alignRaw(4);
    rawSize += 4;
    for (auto &nestedItem : this->{{def_data.typeName}})
    {
      rawSize += nestedItem.calcRawTotalSize();
    }
    {% else %}
    rawSize += this->{{def_data.typeName}}.calcRawTotalSize();
    {% endif %}
    {% elif def_data.boundedArray %}
    {% if def_data.size > 1 %}
    alignRaw({{def_data.size}});
    {% endif %}
    rawSize += {{def_data.boundedArray}} * {{def_data.size}};
    {% elif def_data.isArray %}
    alignRaw(4);
    rawSize += 4;
    {% if def_data.cppType == "string" %}
    for (const auto &textItem : this->{{def_data.typeName}})
    {
      alignRaw(4);
      rawSize += 4 + textItem.size() + 1U;
    }
    {% else %}
    {% if def_data.size == 8 %}
    alignRaw(8);
    {% endif %}
    rawSize += this->{{def_data.typeName}}.size() * {{def_data.size}};
    {% endif %}
    {% elif def_data.cppType == "string" %}
    alignRaw(4);
    rawSize += 4 + this->{{def_data.typeName}}.size() + 1U;
    {% elif def_data.cppType == "header" %}
    alignRaw(4);
    rawSize += 4 + 4 + 4 + this->frame_id.size() + 1U;
    {% else %}
    {% if def_data.size > 1 %}
    alignRaw({{def_data.size}});
    {% endif %}
    rawSize += {{def_data.size}};
    {% endif %}
    }
    {% endfor %}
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
  static constexpr const char *type_name = "{{msg.pkg}}::msg::dds_::{{msg.name}}";
};
};
}

namespace message_traits
{
template<>
struct TypeName<{{msg.pkg}}::msg::{{msg.name}}*> {
  static constexpr const char* value()
  {
    return "{{msg.pkg}}::msg::dds_::{{msg.name}}_";
  }
};
}

#endif
