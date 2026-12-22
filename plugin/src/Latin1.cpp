#include "Latin1.h"

#include <cstddef>
#include <cstdint>

namespace ClaudeChat
{
  namespace
  {
    struct Decoded
    {
      char32_t cp = 0;
      std::size_t len = 0; // 0: invalid
    };

    Decoded Decode(std::string_view s, std::size_t i)
    {
      const auto b0 = static_cast<unsigned char>(s[i]);
      std::size_t len = 0;
      char32_t cp = 0;
      if (b0 < 0x80) {
        return { b0, 1 };
      } else if ((b0 & 0xE0) == 0xC0) {
        len = 2;
        cp = b0 & 0x1F;
      } else if ((b0 & 0xF0) == 0xE0) {
        len = 3;
        cp = b0 & 0x0F;
      } else if ((b0 & 0xF8) == 0xF0) {
        len = 4;
        cp = b0 & 0x07;
      } else {
        return {};
      }
      if (i + len > s.size()) {
        return {};
      }
      for (std::size_t k = 1; k < len; ++k) {
        const auto b = static_cast<unsigned char>(s[i + k]);
        if ((b & 0xC0) != 0x80) {
          return {};
        }
        cp = (cp << 6) | (b & 0x3F);
      }
      return { cp, len };
    }

    // nullptr: no stand-in, keep the original bytes.
    const char* Replacement(char32_t cp)
    {
      switch (cp) {
      case 0x2013:
      case 0x2014:
      case 0x2212:
        return "-";
      case 0x2018:
      case 0x2019:
      case 0x201A:
        return "'";
      case 0x201C:
      case 0x201D:
      case 0x201E:
        return "\"";
      case 0x2026:
        return "...";
      case 0x2192:
        return "->";
      case 0x2190:
        return "<-";
      case 0x2194:
        return "<->";
      case 0x21D2:
        return "=>";
      case 0x2264:
        return "<=";
      case 0x2265:
        return ">=";
      case 0x2260:
        return "!=";
      case 0x2248:
        return "~";
      case 0x2713:
      case 0x2714:
      case 0x2705:
        return "[x]";
      case 0x2717:
      case 0x2718:
      case 0x274C:
        return "x";
      case 0x2022:
        return "*";
      case 0x2009:
      case 0x202F:
        return " ";
      case 0x200B:
        return "";
      case 0x2122:
        return "(TM)";
      case 0x2500:
      case 0x2501:
      case 0x2504:
      case 0x2505:
      case 0x2508:
      case 0x2509:
      case 0x254C:
      case 0x254D:
      case 0x2550:
        return "-";
      case 0x2502:
      case 0x2503:
      case 0x2506:
      case 0x2507:
      case 0x250A:
      case 0x250B:
      case 0x254E:
      case 0x254F:
      case 0x2551:
        return "|";
      default:
        break;
      }
      if (cp >= 0x2500 && cp <= 0x257F) {
        return "+";
      }
      return nullptr;
    }
  }

  std::string ToLatin1(std::string_view utf8, bool keepGreaterEqual)
  {
    std::string out;
    out.reserve(utf8.size());
    for (std::size_t i = 0; i < utf8.size();) {
      const auto d = Decode(utf8, i);
      if (d.len == 0) {
        out += utf8[i++];
        continue;
      }
      const bool keep = keepGreaterEqual && d.cp == 0x2265;
      if (const char* r = keep ? nullptr : Replacement(d.cp)) {
        out += r;
      } else {
        out.append(utf8.substr(i, d.len));
      }
      i += d.len;
    }
    return out;
  }
}
