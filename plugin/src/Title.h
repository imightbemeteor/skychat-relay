#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace SkyChat
{
  // The chat window's title for ImGui: the mod's name and the connected session's, or "Disconnected".
  // It ends in a fixed "###" ID, so that the window stays the same one when the title changes.
  std::string WindowTitle(std::optional<std::string_view> session);
}
