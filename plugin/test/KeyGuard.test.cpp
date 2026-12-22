#include "KeyGuard.h"

#include <catch2/catch_test_macros.hpp>

using ClaudeChat::KeyGuard;

namespace
{
  constexpr std::uint32_t kG = 0x22;
  bool IsDown(float value, float held)
  {
    return value > 0.0F && held == 0.0F;
  }
  bool IsUp(float value, float held)
  {
    return value == 0.0F && held > 0.0F;
  }
}

TEST_CASE("a key typed in the window is neither a press nor a release")
{
  KeyGuard guard;
  const float down = guard.Adjust(true, kG, 1.0F, 0.0F);
  CHECK_FALSE(IsDown(1.0F, down));
  CHECK(down > 0.0F);
  const float repeat = guard.Adjust(true, kG, 1.0F, 0.3F);
  CHECK(repeat == 0.3F);
  const float up = guard.Adjust(true, kG, 0.0F, 0.4F);
  CHECK_FALSE(IsUp(0.0F, up));
}

TEST_CASE("outside typing nothing changes")
{
  KeyGuard guard;
  CHECK(guard.Adjust(false, kG, 1.0F, 0.0F) == 0.0F);
  CHECK(guard.Adjust(false, kG, 1.0F, 0.2F) == 0.2F);
  CHECK(guard.Adjust(false, kG, 0.0F, 0.3F) == 0.3F);
}

TEST_CASE("a key pressed while typing is still guarded when released after typing ended")
{
  KeyGuard guard;
  guard.Adjust(true, kG, 1.0F, 0.0F);
  CHECK_FALSE(IsUp(0.0F, guard.Adjust(false, kG, 0.0F, 0.5F)));
  // and the guard is over: the next press and release pass
  CHECK(IsDown(1.0F, guard.Adjust(false, kG, 1.0F, 0.0F)));
  CHECK(IsUp(0.0F, guard.Adjust(false, kG, 0.0F, 0.2F)));
}

TEST_CASE("a key pressed before typing is released unchanged while typing")
{
  KeyGuard guard;
  guard.Adjust(false, kG, 1.0F, 0.0F);
  CHECK(guard.Adjust(true, kG, 1.0F, 0.2F) == 0.2F);
  CHECK(IsUp(0.0F, guard.Adjust(true, kG, 0.0F, 0.3F)));
}

TEST_CASE("keys are guarded one by one, and a code out of range is left alone")
{
  KeyGuard guard;
  guard.Adjust(true, kG, 1.0F, 0.0F);
  CHECK(IsUp(0.0F, guard.Adjust(true, 0x1E, 0.0F, 0.3F)));
  CHECK(guard.Adjust(true, 4096, 1.0F, 0.0F) == 0.0F);
}

TEST_CASE("a release lost while typing (alt-tab) does not alter the next press and release")
{
  KeyGuard guard;
  guard.Adjust(true, kG, 1.0F, 0.0F); // its key-up never arrives
  CHECK(IsDown(1.0F, guard.Adjust(false, kG, 1.0F, 0.0F)));
  CHECK(IsUp(0.0F, guard.Adjust(false, kG, 0.0F, 0.4F)));
}
