#include "LockUndo.h"

#include <catch2/catch_test_macros.hpp>

using ClaudeChat::LockUndo;

TEST_CASE("no take before the framework has locked")
{
  LockUndo undo;
  CHECK_FALSE(undo.InWindow());
  CHECK_FALSE(undo.FrameStart(false));
  CHECK_FALSE(undo.InWindow());
  CHECK_FALSE(undo.Taken());
}

TEST_CASE("the first typing frame takes once")
{
  LockUndo undo;
  CHECK_FALSE(undo.FrameStart(true));
  CHECK(undo.InWindow());
  CHECK_FALSE(undo.InWindow());
  CHECK_FALSE(undo.FrameStart(true));
  CHECK_FALSE(undo.InWindow());
  CHECK(undo.Taken());
}

TEST_CASE("leaving typing gives back once")
{
  // Switching to watching: the window still renders, so InWindow runs on the next frames.
  LockUndo undo;
  CHECK_FALSE(undo.FrameStart(true));
  CHECK(undo.InWindow());
  CHECK_FALSE(undo.FrameStart(true));
  CHECK_FALSE(undo.InWindow());
  CHECK(undo.FrameStart(false));
  CHECK_FALSE(undo.InWindow());
  CHECK_FALSE(undo.FrameStart(false));
  CHECK_FALSE(undo.Taken());
}

TEST_CASE("a close while typing gives back once")
{
  // A closed window doesn't render, so InWindow is not called after the take.
  LockUndo undo;
  CHECK_FALSE(undo.FrameStart(true));
  CHECK(undo.InWindow());
  CHECK(undo.FrameStart(false));
  CHECK_FALSE(undo.FrameStart(false));
  CHECK_FALSE(undo.Taken());
}

TEST_CASE("watching never takes or gives back")
{
  LockUndo undo;
  for (int i = 0; i < 3; ++i) {
    CHECK_FALSE(undo.FrameStart(false));
    CHECK_FALSE(undo.InWindow());
  }
  CHECK_FALSE(undo.Taken());
}

TEST_CASE("typing again after watching takes again")
{
  LockUndo undo;
  CHECK_FALSE(undo.FrameStart(true));
  CHECK(undo.InWindow());
  CHECK(undo.FrameStart(false));
  CHECK_FALSE(undo.FrameStart(true));
  CHECK(undo.InWindow());
  CHECK(undo.Taken());
}
