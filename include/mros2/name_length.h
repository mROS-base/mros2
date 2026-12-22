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

// Why a node or topic name is not valid in ROS 2, or nullptr if it is. The
// rules of rmw_validate_node_name() and rmw_validate_full_topic_name(). A
// topic name may start with '/': mros2 has no namespaces, so "/chatter" and
// "chatter" are the same topic. The length is checked when the topic is
// created, against MAX_TOPICNAME_LENGTH.
constexpr const char *nameError(const char *name, bool topic)
{
  if (topic && *name == '/')
  {
    ++name;
  }
  if (*name == '\0')
  {
    return "it is empty";
  }
  bool tokenStart = true;
  for (; *name != '\0'; ++name)
  {
    const char c = *name;
    const bool digit = c >= '0' && c <= '9';
    if (topic && c == '/')
    {
      if (tokenStart)
      {
        return "it has \"//\"";
      }
      tokenStart = true;
      continue;
    }
    if (!digit && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
        c != '_')
    {
      return topic ? "only letters, digits, '_' and '/' are allowed"
                   : "only letters, digits and '_' are allowed";
    }
    if (tokenStart && digit)
    {
      return topic ? "a digit must not come first, also after a '/'"
                   : "a digit must not come first";
    }
    tokenStart = false;
  }
  return tokenStart ? "it ends with '/'" : nullptr;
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
