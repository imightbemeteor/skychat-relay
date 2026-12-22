#include "Placement.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>

namespace ClaudeChat
{
  namespace
  {
    std::string_view Trim(std::string_view s) noexcept
    {
      while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\xEF' ||
                               s.front() == '\xBB' || s.front() == '\xBF')) {
        s.remove_prefix(1);
      }
      while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.remove_suffix(1);
      }
      return s;
    }

    bool EqualsIgnoreCase(std::string_view a, std::string_view b) noexcept
    {
      return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char l, char r) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
        return lower(l) == lower(r);
      });
    }

    std::optional<float> Number(std::string_view s) noexcept
    {
      float value = 0.0f;
      const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
      if (ec != std::errc{} || end != s.data() + s.size() || !std::isfinite(value)) {
        return std::nullopt;
      }
      return value;
    }

    bool Same(const Placement& a, const Placement& b) noexcept
    {
      const auto close = [](float l, float r) { return std::fabs(l - r) < 0.5f; };
      return close(a.x, b.x) && close(a.y, b.y) && close(a.width, b.width) && close(a.height, b.height) &&
             a.fontPercent == b.fontPercent;
    }
  }

  int StepFontPercent(int percent, bool up) noexcept
  {
    constexpr int kStep = 5;
    return std::clamp(percent + (up ? kStep : -kStep), kMinFontPercent, kMaxFontPercent);
  }

  std::optional<Placement> ParsePlacement(std::string_view text) noexcept
  {
    std::optional<float> x, y, width, height, fontPercent;
    bool inWindow = false;
    while (!text.empty()) {
      const auto eol = text.find('\n');
      auto line = Trim(text.substr(0, eol));
      text = eol == std::string_view::npos ? std::string_view{} : text.substr(eol + 1);
      if (line.empty() || line.front() == ';' || line.front() == '#') {
        continue;
      }
      if (line.front() == '[') {
        inWindow = line.back() == ']' && EqualsIgnoreCase(Trim(line.substr(1, line.size() - 2)), "Window");
        continue;
      }
      const auto eq = line.find('=');
      if (!inWindow || eq == std::string_view::npos) {
        continue;
      }
      const auto key = Trim(line.substr(0, eq));
      const auto value = Number(Trim(line.substr(eq + 1)));
      if (EqualsIgnoreCase(key, "X")) {
        x = value;
      } else if (EqualsIgnoreCase(key, "Y")) {
        y = value;
      } else if (EqualsIgnoreCase(key, "Width")) {
        width = value;
      } else if (EqualsIgnoreCase(key, "Height")) {
        height = value;
      } else if (EqualsIgnoreCase(key, "FontPercent")) {
        fontPercent = value;
      }
    }
    if (!x || !y || !width || !height || *width <= 0.0f || *height <= 0.0f) {
      return std::nullopt;
    }
    // Clamped before the cast, which a huge number would overflow.
    const float percent = std::clamp(fontPercent.value_or(static_cast<float>(kDefaultFontPercent)),
        static_cast<float>(kMinFontPercent), static_cast<float>(kMaxFontPercent));
    return Placement{ *x, *y, *width, *height, static_cast<int>(std::lround(percent)) };
  }

  std::string FormatPlacement(const Placement& placement)
  {
    char buffer[256];
    std::snprintf(buffer, sizeof buffer,
        "; Written by ClaudeChat: where the chat window was last left, and its text size in percent (50 to 200).\n"
        "; Delete it to recentre the window and reset the size.\n"
        "[Window]\nX = %.0f\nY = %.0f\nWidth = %.0f\nHeight = %.0f\nFontPercent = %d\n",
        placement.x, placement.y, placement.width, placement.height, placement.fontPercent);
    return buffer;
  }

  Placement FitPlacement(Placement p, float screenX, float screenY, float screenWidth, float screenHeight) noexcept
  {
    p.width = std::min(p.width, screenWidth);
    p.height = std::min(p.height, screenHeight);
    p.x = std::clamp(p.x, screenX, screenX + screenWidth - p.width);
    p.y = std::clamp(p.y, screenY, screenY + screenHeight - p.height);
    return p;
  }

  PlacementSaver::PlacementSaver(std::optional<Placement> written) noexcept :
    _written(written)
  {}

  bool PlacementSaver::Observe(const Placement& current, int64_t nowMs) noexcept
  {
    if (_written && Same(current, *_written)) {
      _pending.reset();
      return false;
    }
    if (!_pending || !Same(current, *_pending)) {
      _pending = current;
      _pendingSince = nowMs;
      return false;
    }
    if (nowMs - _pendingSince < kSettleMs) {
      return false;
    }
    _written = current;
    _pending.reset();
    return true;
  }
}
