#pragma once

namespace SkyChat
{
  // Decides when the hotkey leaves typing: on its key-up, and only if it went down while typing.
  //
  // Leaving on key-down would let the key-up reach the game and other plugins (Community Shaders
  // toggles its performance overlay on F10's key-up). And the press that opened the window must
  // not count, however long it is held. ImGui can report that same press as a fresh one a frame or
  // more after the window opened, so its word is not enough: until the key has really been up
  // since typing began, nothing counts.
  class HotkeyHold
  {
  public:
    // Typing has just begun, whatever began it.
    void Entered() noexcept;

    // Call once a frame while typing. down: the key is physically down now. pressed and released:
    // what ImGui reports for this frame (pressed only with the modifier held). Returns true when
    // the hotkey leaves typing. A quick tap that opened the window can be up before ImGui reports
    // it, and then looks like a new one: the caller must ignore a leave right after the opening
    // (Window.cpp's TakeToggleSlot, 300 ms).
    bool Step(bool down, bool pressed, bool released) noexcept;

  private:
    bool _waitForUp = false; // the key has not been seen up since typing began
    bool _armed = false;     // it went down while typing
  };
}
