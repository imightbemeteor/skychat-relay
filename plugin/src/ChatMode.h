#pragma once

namespace SkyChat
{
  enum class Mode
  {
    Closed,   // no window
    Typing,   // the window is up with its text box focused; the game's input is blocked
    Watching, // the window stays on screen but the game has the input; the user can play
  };

  enum class ModeEvent
  {
    Hotkey, // the chat hotkey was pressed
    Escape, // Escape was pressed while typing
    Close,  // the window was closed (the title bar's X, /close, or the game shutting the overlay)
  };

  // The next window mode for an event. The hotkey brings the window up for typing, from closed or
  // watching, and hides it while typing. Escape goes from typing to watching, and changes nothing in any
  // other mode. A close from any mode closes. Sending a message changes no mode (the window stays
  // in typing, for the next one), so it is not an event.
  Mode NextMode(Mode now, ModeEvent event) noexcept;
}
