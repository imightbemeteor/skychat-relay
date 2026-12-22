#pragma once

#include <bitset>
#include <cstdint>

namespace ClaudeChat
{
  // Keeps keys typed in the chat window from other mods that read the game's input queue.
  //
  // SKSE Menu Framework hides the queue from the game while a window takes the keyboard, but a
  // mod that hooks the same dispatch and was loaded after the framework reads each event first
  // (Wheeler does, and opened its wheel on G). Such mods act on a key going down (value above 0
  // with a held time of 0) and on a key going up (value 0 with a held time above 0). The
  // framework looks only at whether the value is above 0. So while typing, a key going down is
  // given a small held time and a key going up is given none: neither reads as a press or a
  // release any more, and the framework still sees the key down, then up.
  //
  // Not thread-safe: every call comes from the thread that dispatches input.
  class KeyGuard
  {
  public:
    // The held time given to a key that goes down while typing.
    static constexpr float kHeld = 0.0001F;

    // One keyboard button event. `typing`: the chat window has the keyboard. Returns the held
    // time the event is to carry on.
    //
    // A key that went down while typing stays guarded until it goes up, also if typing has
    // ended by then, so nobody gets a release without its press. A key that went down before
    // typing began is released unchanged: whoever saw the press is owed the release.
    float Adjust(bool typing, std::uint32_t scanCode, float value, float heldSecs) noexcept;

  private:
    std::bitset<256> _down; // keys that went down while typing and have not gone up
  };
}
