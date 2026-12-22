#include "Ini.h"

#include <algorithm>
#include <cctype>
#include <fstream>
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
  }

  bool EqualsIgnoreCase(std::string_view a, std::string_view b)
  {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
      return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
    });
  }

  void ReadIni(const std::filesystem::path& ini, std::string_view section,
      const std::function<void(std::string_view name, std::string_view value)>& onSetting)
  {
    std::ifstream in{ ini, std::ios::binary };
    if (!in) {
      return;
    }
    bool inSection = false;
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
        inSection = line.back() == ']' && EqualsIgnoreCase(Trim(line.substr(1, line.size() - 2)), section);
        continue;
      }
      const auto eq = line.find('=');
      if (!inSection || eq == std::string_view::npos) {
        continue;
      }
      onSetting(Trim(line.substr(0, eq)), Trim(line.substr(eq + 1)));
    }
  }

  bool LoadOpenOnConnect(const std::filesystem::path& ini)
  {
    bool open = true;
    try {
      ReadIni(ini, "Window", [&open](std::string_view name, std::string_view value) {
        if (!EqualsIgnoreCase(name, "OpenOnConnect")) {
          return;
        }
        if (EqualsIgnoreCase(value, "false")) {
          open = false;
        } else if (EqualsIgnoreCase(value, "true")) {
          open = true;
        }
      });
    } catch (...) {
      return true;
    }
    return open;
  }
}
