#include "EnterKey.h"

#include <catch2/catch_test_macros.hpp>

using ClaudeChat::NewlineAction;
using ClaudeChat::OnNewlineChar;

TEST_CASE("a fresh Enter press sends")
{
  CHECK(OnNewlineChar(true, true) == NewlineAction::Send);
}

// Found in game 2026-11-28: Community Shaders opened its Effects 11 editor on Shift+Enter, the
// Enter key-up never reached the window, and every key repeat sent again.
TEST_CASE("a held or stuck Enter (key repeat) does nothing")
{
  CHECK(OnNewlineChar(true, false) == NewlineAction::Drop);
}

TEST_CASE("a newline without Enter pressed (a paste) is kept")
{
  CHECK(OnNewlineChar(false, false) == NewlineAction::Keep);
}
