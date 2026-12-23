#include "Command.h"

#include <algorithm>
#include <cctype>

namespace SkyChat
{
  namespace
  {
    bool IsSpace(char c)
    {
      return std::isspace(static_cast<unsigned char>(c)) != 0;
    }

    // `known` is in lower case.
    bool Matches(std::string_view text, std::string_view known)
    {
      return std::ranges::equal(text, known,
          [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == static_cast<unsigned char>(b); });
    }
  }

  std::optional<Command> ParseCommand(std::string_view text)
  {
    while (!text.empty() && IsSpace(text.front())) {
      text.remove_prefix(1);
    }
    while (!text.empty() && IsSpace(text.back())) {
      text.remove_suffix(1);
    }
    for (const auto& info : kCommands) {
      if (Matches(text, info.name) || Matches(text, info.shortForm)) {
        return info.command;
      }
    }
    return std::nullopt;
  }
}
