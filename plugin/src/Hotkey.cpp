#include "Hotkey.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <format>
#include <fstream>
#include <optional>
#include <string>

namespace ClaudeChat
{
  namespace
  {
    std::string_view Trim(std::string_view s)
    {
      const auto isSpace = [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; };
      while (!s.empty() && isSpace(s.front())) {
        s.remove_prefix(1);
      }
      while (!s.empty() && isSpace(s.back())) {
        s.remove_suffix(1);
      }
      return s;
    }

    bool EqualsIgnoreCase(std::string_view a, std::string_view b)
    {
      return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
        return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
      });
    }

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
      std::ifstream in{ ini, std::ios::binary };
      if (!in) {
        return config;
      }
      bool inHotkey = false;
      bool first = true;
      std::string raw;
      while (std::getline(in, raw)) {
        std::string_view line = raw;
        if (first && line.starts_with("\xEF\xBB\xBF")) {
          line.remove_prefix(3); // UTF-8 BOM
        }
        first = false;
        if (const auto comment = line.find_first_of(";#"); comment != std::string_view::npos) {
          line = line.substr(0, comment);
        }
        line = Trim(line);
        if (line.empty()) {
          continue;
        }
        if (line.front() == '[') {
          inHotkey = line.back() == ']' && EqualsIgnoreCase(Trim(line.substr(1, line.size() - 2)), "Hotkey");
          continue;
        }
        const auto eq = line.find('=');
        if (!inHotkey || eq == std::string_view::npos) {
          continue;
        }
        const auto name = Trim(line.substr(0, eq));
        const auto value = Trim(line.substr(eq + 1));
        if (EqualsIgnoreCase(name, "Key")) {
          if (const auto key = ParseKey(value)) {
            config.key = *key;
          }
        } else if (EqualsIgnoreCase(name, "Modifier")) {
          if (const auto modifier = ParseModifier(value)) {
            config.modifier = *modifier;
          }
        }
      }
    } catch (...) {
      return HotkeyConfig{};
    }
    return config;
  }
}
