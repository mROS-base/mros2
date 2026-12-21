// Checks that a topic or type name fits the arrays of rtps::TopicData.
#ifndef MROS2_NAME_LENGTH_H
#define MROS2_NAME_LENGTH_H

#include <cstddef>
#include <type_traits>

namespace message_traits
{
template <class T>
struct TypeName;
}

namespace mros2
{
namespace detail
{

// Bytes a name needs, with the terminating NUL.
constexpr std::size_t nameSize(const char *name)
{
  std::size_t size = 1;
  while (*name++ != '\0')
  {
    ++size;
  }
  return size;
}

// Size of the type name of T if it is known at compile time, otherwise 0:
// headers from an older mros2_header_generator have a value() that is not
// constexpr. Those are checked only at run time.
template <class T, class = void>
struct StaticTypeNameSize : std::integral_constant<std::size_t, 0>
{
};

template <class T>
struct StaticTypeNameSize<
    T, std::enable_if_t<(nameSize(message_traits::TypeName<T *>::value()) > 0)>>
    : std::integral_constant<std::size_t,
                             nameSize(message_traits::TypeName<T *>::value())>
{
};

// The compiler prints the template arguments with the error, so the message
// type, the size it needs and the current limit are all visible.
template <class Message, std::size_t NeededLength, std::size_t MaxTypeNameLength>
struct TypeNameFits
{
  static_assert(NeededLength <= MaxTypeNameLength,
                "The type name of this message is too long: raise "
                "MAX_TYPENAME_LENGTH to NeededLength or more "
                "(see platform/rtps/config.h)");
  static constexpr bool value = true;
};

}  // namespace detail
}  // namespace mros2

#endif  // MROS2_NAME_LENGTH_H
