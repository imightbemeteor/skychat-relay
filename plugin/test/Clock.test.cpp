#include "Clock.h"

#include <catch2/catch_test_macros.hpp>

using namespace ClaudeChat;

TEST_CASE("FormatClock gives 12-hour labels")
{
  CHECK(FormatClock(23, 17) == "11:17 PM");
  CHECK(FormatClock(0, 5) == "12:05 AM");
  CHECK(FormatClock(12, 0) == "12:00 PM");
  CHECK(FormatClock(9, 3) == "9:03 AM");
}
