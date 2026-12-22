#include "ChatMode.h"

#include <catch2/catch_test_macros.hpp>

using ClaudeChat::Mode;
using ClaudeChat::ModeEvent;
using ClaudeChat::NextMode;

TEST_CASE("the hotkey opens a closed window for typing")
{
  CHECK(NextMode(Mode::Closed, ModeEvent::Hotkey) == Mode::Typing);
}

TEST_CASE("the hotkey switches typing to watching")
{
  CHECK(NextMode(Mode::Typing, ModeEvent::Hotkey) == Mode::Watching);
}

TEST_CASE("the hotkey switches watching to typing")
{
  CHECK(NextMode(Mode::Watching, ModeEvent::Hotkey) == Mode::Typing);
}

TEST_CASE("Escape goes from typing to watching")
{
  CHECK(NextMode(Mode::Typing, ModeEvent::Escape) == Mode::Watching);
}

TEST_CASE("an Escape while watching or closed changes nothing")
{
  CHECK(NextMode(Mode::Watching, ModeEvent::Escape) == Mode::Watching);
  CHECK(NextMode(Mode::Closed, ModeEvent::Escape) == Mode::Closed);
}

TEST_CASE("a close from any mode closes")
{
  CHECK(NextMode(Mode::Closed, ModeEvent::Close) == Mode::Closed);
  CHECK(NextMode(Mode::Typing, ModeEvent::Close) == Mode::Closed);
  CHECK(NextMode(Mode::Watching, ModeEvent::Close) == Mode::Closed);
}
