#pragma once

#include <cstdint>
#include <string>

namespace ClaudeChat
{
  // 12-hour clock label: "11:17 PM", "12:05 AM", "12:00 PM".
  std::string FormatClock(int hour24, int minute);
  // Local time of an epoch-ms instant, through FormatClock.
  std::string ClockLabel(int64_t epochMs);
}
