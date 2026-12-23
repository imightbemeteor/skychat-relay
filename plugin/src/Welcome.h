#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace SkyChat
{
  // One line of the help: a key or command, a command's short form, and what it does.
  struct HelpRow
  {
    std::string key;
    std::string shortForm; // empty for a key
    std::string what;
  };

  // The keys, then every command. `hotkey` as HotkeyText names it; `hotkeyHides` is false for a key
  // that the window cannot read while typing, so that it only opens.
  std::vector<HelpRow> HelpRows(std::string_view hotkey, bool hotkeyHides);

  // The welcome's lines under its title: how to connect, or once connected how to talk.
  std::span<const std::string_view> WelcomeLines(bool connected);
}
