// Node and topic names as arguments. If the compiler can see that a name is
// not valid, as for a string literal, it stops the build and says why. This
// needs optimization (-Og is enough). It never stops at a valid name; every
// name is also checked when the node, publisher or subscriber is created.
#ifndef MROS2_NAMES_H
#define MROS2_NAMES_H

#include <cstddef>
#include <string>
#include <type_traits>
#include <utility>

#include "rtps/config.h"

// Without optimization the compiler also keeps the calls that never happen.
#if defined(__has_attribute) && defined(__OPTIMIZE__)
#if __has_attribute(error)
#define MROS2_NAME_ERROR(text) __attribute__((error(text)))
#define MROS2_NAME_INLINE __attribute__((always_inline)) inline
#endif
#endif

namespace mros2
{
namespace detail
{

enum class NameError
{
  none,
  empty,
  character,
  digit,
  slash,
  length
};

// The rules of ROS 2 (rmw_validate_node_name, rmw_validate_full_topic_name).
// A topic name has no '/' at the start, because mros2 puts "rt/" before it.
constexpr NameError checkName(const char *name, bool topic)
{
  if (*name == '\0')
  {
    return NameError::empty;
  }
  std::size_t length = 0;
  bool tokenStart = true;
  for (; name[length] != '\0'; ++length)
  {
    const char c = name[length];
    const bool digit = c >= '0' && c <= '9';
    if (topic && c == '/')
    {
      if (tokenStart)
      {
        return NameError::slash;
      }
      tokenStart = true;
      continue;
    }
    if (!digit && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
        c != '_')
    {
      return NameError::character;
    }
    if (tokenStart && digit)
    {
      return NameError::digit;
    }
    tokenStart = false;
  }
  if (tokenStart)
  {
    return NameError::slash;
  }
  // "rt/" and the terminating NUL
  if (topic && length + 4 > rtps::Config::MAX_TOPICNAME_LENGTH)
  {
    return NameError::length;
  }
  return NameError::none;
}

constexpr const char *nameErrorText(NameError error)
{
  switch (error)
  {
  case NameError::empty:
    return "it is empty";
  case NameError::character:
    return "only letters, digits and '_' are allowed, and '/' in a topic name";
  case NameError::digit:
    return "a digit must not come first, also after a '/'";
  case NameError::slash:
    return "a '/' must not come first, last or twice in a row; mros2 adds the "
           "first one";
  case NameError::length:
    return "it is too long, see MAX_TOPICNAME_LENGTH in platform/rtps/config.h";
  case NameError::none:
    break;
  }
  return "";
}

#ifdef MROS2_NAME_ERROR
// Never defined. A call that is still there after optimization is an error.
MROS2_NAME_ERROR("this node or topic name is empty")
void nameIsEmpty();
MROS2_NAME_ERROR("this node or topic name has a character that ROS 2 does not "
                 "allow: use only letters, digits and '_', and '/' in a topic")
void nameHasBadCharacter();
MROS2_NAME_ERROR("this node or topic name, or a part of it after a '/', starts "
                 "with a digit")
void nameHasDigitFirst();
MROS2_NAME_ERROR("a topic name in mros2 must not start or end with '/' or have "
                 "'//': mros2 adds the first '/', so write \"chatter\" for "
                 "/chatter")
void nameHasBadSlash();
MROS2_NAME_ERROR("this topic name is too long: see MAX_TOPICNAME_LENGTH in "
                 "platform/rtps/config.h")
void nameIsTooLong();

// True only if the compiler has worked out that the condition holds.
MROS2_NAME_INLINE bool surely(bool condition)
{
  return __builtin_constant_p(condition) && condition;
}

MROS2_NAME_INLINE bool isDigit(char c) { return c >= '0' && c <= '9'; }

MROS2_NAME_INLINE bool isAllowed(char c, bool topic)
{
  return isDigit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         c == '_' || c == '\0' || (topic && c == '/');
}

// The same rules as checkName(), but without a loop, which the compiler would
// not work out at -Og.
template <bool Topic, std::size_t N, std::size_t... I>
MROS2_NAME_INLINE void checkVisibleName(const char (&name)[N],
                                        std::index_sequence<I...>)
{
  if (surely((... || !isAllowed(name[I], Topic))))
  {
    nameHasBadCharacter();
  }
  else if (surely(isDigit(name[0]) ||
                  (... || (name[I] == '/' && isDigit(name[I + 1])))))
  {
    nameHasDigitFirst();
  }
  else if (surely(name[0] == '/' ||
                  (... || (name[I] == '/' &&
                          (name[I + 1] == '/' || name[I + 1] == '\0')))))
  {
    nameHasBadSlash();
  }
}
#else
#define MROS2_NAME_INLINE inline
#endif

template <bool Topic>
class Name
{
public:
  template <std::size_t N>
  MROS2_NAME_INLINE Name(const char (&name)[N]) : name_(name)
  {
#ifdef MROS2_NAME_ERROR
    // "rt/" and the terminating NUL
    if (Topic && surely(__builtin_strlen(name) + 4 >
                        rtps::Config::MAX_TOPICNAME_LENGTH))
    {
      nameIsTooLong();
    }
    else if (surely(name[0] == '\0'))
    {
      nameIsEmpty();
    }
    else if constexpr (N > 1 && N <= 256)
    {
      checkVisibleName<Topic>(name, std::make_index_sequence<N - 1>());
    }
#endif
  }

  // Names that are known only at run time.
  template <std::size_t N>
  Name(char (&name)[N]) : name_(name) {}
  template <class Pointer,
            std::enable_if_t<std::is_same<Pointer, const char *>::value ||
                                 std::is_same<Pointer, char *>::value,
                             int> = 0>
  Name(const Pointer &name) : name_(name) {}
  Name(const std::string &name) : name_(name.c_str()) {}

  const char *c_str() const { return name_; }
  NameError error() const { return checkName(name_, Topic); }

private:
  const char *name_; // valid during the call it is an argument of
};

}  // namespace detail

using NodeName = detail::Name<false>;
using TopicName = detail::Name<true>;

}  // namespace mros2

#endif  // MROS2_NAMES_H
