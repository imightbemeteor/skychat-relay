#include "Clock.h"

#include <ctime>
#include <cstdio>

namespace ClaudeChat
{
  std::string FormatClock(int hour24, int minute)
  {
    const int h12 = hour24 % 12 == 0 ? 12 : hour24 % 12;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d:%02d %s", h12, minute, hour24 % 24 >= 12 ? "PM" : "AM");
    return buf;
  }

  std::string ClockLabel(int64_t epochMs)
  {
    const std::time_t t = static_cast<std::time_t>(epochMs / 1000);
    std::tm local{};
    if (localtime_s(&local, &t) != 0) {
      return {};
    }
    return FormatClock(local.tm_hour, local.tm_min);
  }
}
