#pragma once

#include <filesystem>
#include <functional>
#include <string_view>

namespace ClaudeChat
{
  // Reads the settings file. Game-free so it can be unit-tested.

  bool EqualsIgnoreCase(std::string_view a, std::string_view b);

  // Calls `onSetting` with the name and value, both trimmed, of each `name = value` line in `[section]`,
  // whose name may be in any case. Comments start with ; or #. A missing file has no settings. May throw
  // what `onSetting` or an allocation throws.
  void ReadIni(const std::filesystem::path& ini, std::string_view section,
      const std::function<void(std::string_view name, std::string_view value)>& onSetting);

  // `[Window]` `OpenOnConnect` (true or false, any case): whether a session that asks to connect opens
  // the window. True when missing or not understood. Never throws.
  bool LoadOpenOnConnect(const std::filesystem::path& ini);
}
