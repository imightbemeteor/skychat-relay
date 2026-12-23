#include "HotkeyHold.h"

#include <catch2/catch_test_macros.hpp>

using SkyChat::HotkeyHold;

TEST_CASE("a press while typing leaves on its key-up")
{
  HotkeyHold hold;
  hold.Entered();
  CHECK_FALSE(hold.Step(false, false, false));
  CHECK_FALSE(hold.Step(true, true, false));
  CHECK_FALSE(hold.Step(true, false, false)); // held
  CHECK(hold.Step(false, false, true));
  CHECK_FALSE(hold.Step(false, false, false)); // once
}

TEST_CASE("the press that opened the window never leaves, however late ImGui reports it")
{
  // The frame on which ImGui reports the press as fresh, counted from the one that began typing.
  for (int fresh = 0; fresh < 4; ++fresh) {
    HotkeyHold hold;
    hold.Entered();
    for (int frame = 0; frame < 60; ++frame) {
      CHECK_FALSE(hold.Step(true, frame == fresh, false));
    }
    CHECK_FALSE(hold.Step(false, false, true));
    // The next press counts.
    CHECK_FALSE(hold.Step(true, true, false));
    CHECK(hold.Step(false, false, true));
  }
}

TEST_CASE("the opening press is over before ImGui reports its key-up")
{
  HotkeyHold hold;
  hold.Entered();
  CHECK_FALSE(hold.Step(true, true, false));
  CHECK_FALSE(hold.Step(false, false, false)); // up, but ImGui is a frame behind
  CHECK_FALSE(hold.Step(false, false, true));
}

TEST_CASE("an opening tap that ImGui reports only after the key is up counts, so the caller needs its time limit")
{
  HotkeyHold hold;
  hold.Entered();
  CHECK_FALSE(hold.Step(false, false, false)); // up already
  CHECK_FALSE(hold.Step(false, true, false));  // the tap, late
  CHECK(hold.Step(false, false, true));        // TakeToggleSlot in Window.cpp drops this one
}

TEST_CASE("a key-up without a press while typing does nothing")
{
  HotkeyHold hold;
  hold.Entered();
  CHECK_FALSE(hold.Step(false, false, false));
  CHECK_FALSE(hold.Step(false, false, true));
}

TEST_CASE("typing again forgets a press that had not come up")
{
  HotkeyHold hold;
  hold.Entered();
  CHECK_FALSE(hold.Step(false, false, false));
  CHECK_FALSE(hold.Step(true, true, false));
  hold.Entered(); // Escape left typing meanwhile, and the key is still down
  CHECK_FALSE(hold.Step(true, false, false));
  CHECK_FALSE(hold.Step(false, false, true));
}
