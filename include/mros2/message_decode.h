#ifndef MROS2_MESSAGE_DECODE_H
#define MROS2_MESSAGE_DECODE_H

#include <cstdint>
#include <type_traits>
#include <utility>

namespace mros2
{

  // The bounded or legacy decoder is selected by overloading on
  // std::true_type and std::false_type, so only the selected call is
  // instantiated and a message that has only one of the two decoders still
  // compiles. This header does not need C++17 (no std::void_t or
  // if constexpr), although mros2 as a whole does.
  template <class...>
  struct MakeVoid
  {
    typedef void type;
  };

  template <class T, class = void>
  struct HasBoundedCopyFromBuf : std::false_type {};

  template <class T>
  struct HasBoundedCopyFromBuf<
      T, typename MakeVoid<decltype(std::declval<T &>().copyFromBuf(
             std::declval<const uint8_t *>(),
             std::declval<uint32_t>()))>::type>
      : std::true_type {};

  template <class T, class = void>
  struct HasBoundedValidateFromBuf : std::false_type {};

  template <class T>
  struct HasBoundedValidateFromBuf<
      T, typename MakeVoid<decltype(std::declval<const T &>().validateFromBuf(
             std::declval<const uint8_t *>(),
             std::declval<uint32_t>()))>::type>
      : std::true_type {};

  template <class T>
  bool copyMessageFromBuffer(T &message, const uint8_t *data, uint32_t size,
                             std::true_type /* bounded */)
  {
    return message.copyFromBuf(data, size);
  }

  template <class T>
  bool copyMessageFromBuffer(T &message, const uint8_t *data, uint32_t,
                             std::false_type /* legacy */)
  {
    message.copyFromBuf(data);
    return true;
  }

  template <class T>
  bool copyMessageFromBoundedBuffer(
      T &message, const uint8_t *data, uint32_t size)
  {
    return copyMessageFromBuffer(message, data, size,
                                 HasBoundedCopyFromBuf<T>());
  }

  template <class T>
  bool validateMessageBuffer(const uint8_t *data, uint32_t size,
                             std::true_type /* bounded */)
  {
    T message;
    return message.validateFromBuf(data, size);
  }

  // A legacy header has no validator, and its decoder does not check the
  // payload size either.
  template <class T>
  bool validateMessageBuffer(const uint8_t *, uint32_t,
                             std::false_type /* legacy */)
  {
    return true;
  }


  // The payload check that the Reader runs for a T subscription before the
  // application callback. The payload must start with a little-endian CDR
  // encapsulation header, followed by a body that T's validator accepts (a
  // legacy header has no validator).
  template <class T>
  bool validateSerializedPayload(const uint8_t *data, uint32_t size)
  {
    if (data == nullptr || size < 4 || data[0] != 0 || data[1] != 1) {
      return false;
    }
    return validateMessageBuffer<T>(data + 4, size - 4U,
                                    HasBoundedValidateFromBuf<T>());
  }

} // namespace mros2

#endif // MROS2_MESSAGE_DECODE_H
