#include "Title.h"

namespace SkyChat
{
  std::string WindowTitle(std::optional<std::string_view> session)
  {
    std::string title = "SkyChat Relay | ";
    // ImGui hides what follows "##" and makes the ID from "###", so no two number signs of a name may touch.
    // It also stops at a NUL, which would cut the ID off; every control character becomes a space.
    for (const char raw : session.value_or("Disconnected")) {
      const auto byte = static_cast<unsigned char>(raw);
      const char c = byte < 0x20 || byte == 0x7F ? ' ' : raw;
      if (c == '#' && title.back() == '#') {
        title += ' ';
      }
      title += c;
    }
    if (title.back() == '#') {
      title += ' ';
    }
    title += "###SkyChat";
    return title;
  }
}
