#include "EnterKey.h"

#include <catch2/catch_test_macros.hpp>

using ClaudeChat::NewlineAction;
using ClaudeChat::OnNewlineChar;

TEST_CASE("a fresh Enter press sends")
{
  CHECK(OnNewlineChar(true, true, false) == NewlineAction::Send);
}

TEST_CASE("a fresh Shift+Enter press adds a line")
{
  CHECK(OnNewlineChar(true, true, true) == NewlineAction::Keep);
}

// Found in game 2026-11-28: Community Shaders opened its Effects 11 editor on Shift+Enter, the
// Enter key-up never reached the window, and every key repeat sent again.
TEST_CASE("a held or stuck Enter (key repeat) does nothing")
{
  CHECK(OnNewlineChar(true, false, false) == NewlineAction::Drop);
  CHECK(OnNewlineChar(true, false, true) == NewlineAction::Drop);
}

TEST_CASE("a newline without Enter pressed (a paste) is kept")
{
  CHECK(OnNewlineChar(false, false, false) == NewlineAction::Keep);
  CHECK(OnNewlineChar(false, false, true) == NewlineAction::Keep);
}
