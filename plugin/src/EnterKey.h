#pragma once

namespace ClaudeChat
{
  enum class NewlineAction
  {
    Keep, // let the box insert it
    Send, // drop it and send the message
    Drop, // drop it and do nothing
  };

  // What to do with a '\n' that ImGui's multi-line box is about to insert (its char filter).
  // enterDown: Enter or keypad Enter was pressed this frame, key repeats included.
  // enterFresh: it was pressed this frame and is not a key repeat.
  // Only a fresh press sends: a key held down, or one whose key-up was lost to another overlay,
  // must not send again and again. A '\n' with no Enter pressed comes from a paste and is kept.
  // Ctrl+Enter (a new line) never gets here: the box treats it as "validate" (see Window.cpp).
  NewlineAction OnNewlineChar(bool enterDown, bool enterFresh) noexcept;
}
