#include "Hotkey.h"

#include "Ini.h"

#include <charconv>
#include <format>
#include <optional>
#include <string>

namespace ClaudeChat
{
  namespace
  {
    std::optional<uint32_t> ParseKey(std::string_view value)
    {
      int base = 10;
      if (value.size() > 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X')) {
        value.remove_prefix(2);
        base = 16;
      }
      uint32_t key = 0;
      const auto [end, ec] = std::from_chars(value.data(), value.data() + value.size(), key, base);
      if (ec != std::errc{} || end != value.data() + value.size() || key == 0 || key > 0xFF) {
        return std::nullopt;
      }
      return key;
    }

    std::optional<HotkeyConfig::Modifier> ParseModifier(std::string_view value)
    {
      for (const auto m : { HotkeyConfig::None, HotkeyConfig::Shift, HotkeyConfig::Ctrl, HotkeyConfig::Alt }) {
        if (EqualsIgnoreCase(value, ModifierName(m))) {
          return m;
        }
      }
      return std::nullopt;
    }
  }

  std::string_view ModifierName(HotkeyConfig::Modifier modifier)
  {
    switch (modifier) {
    case HotkeyConfig::None:
      return "none";
    case HotkeyConfig::Shift:
      return "shift";
    case HotkeyConfig::Ctrl:
      return "ctrl";
    case HotkeyConfig::Alt:
      return "alt";
    }
    return "none";
  }

  std::string HotkeyText(const HotkeyConfig& config)
  {
    std::string key;
    if (config.key >= 0x3B && config.key <= 0x44) { // F1..F10
      key = "F" + std::to_string(config.key - 0x3B + 1);
    } else if (config.key == 0x57) {
      key = "F11";
    } else if (config.key == 0x58) {
      key = "F12";
    } else {
      key = std::format("0x{:02X}", config.key);
    }
    switch (config.modifier) {
    case HotkeyConfig::None:
      return key;
    case HotkeyConfig::Shift:
      return "Shift+" + key;
    case HotkeyConfig::Ctrl:
      return "Ctrl+" + key;
    case HotkeyConfig::Alt:
      return "Alt+" + key;
    }
    return key;
  }

  HotkeyConfig LoadHotkey(const std::filesystem::path& ini)
  {
    HotkeyConfig config;
    try {
      ReadIni(ini, "Hotkey", [&config](std::string_view name, std::string_view value) {
        if (EqualsIgnoreCase(name, "Key")) {
          if (const auto key = ParseKey(value)) {
            config.key = *key;
          }
        } else if (EqualsIgnoreCase(name, "Modifier")) {
          if (const auto modifier = ParseModifier(value)) {
            config.modifier = *modifier;
          }
        }
      });
    } catch (...) {
      return HotkeyConfig{};
    }
    return config;
  }
}
