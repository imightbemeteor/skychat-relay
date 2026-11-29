#pragma once

namespace ClaudeChat
{
	enum class Mode
	{
		Closed,    // no window
		Typing,    // the window is up with its text box focused; the game's input is blocked
		Watching,  // the window stays on screen but the game has the input; the user can play
	};

	enum class ModeEvent
	{
		Hotkey,  // the chat hotkey was pressed
		Sent,    // a message was sent
		Close,   // the window was closed (Escape, or the game shutting the overlay)
	};

	// The next window mode for an event.
	// The hotkey opens a closed window for typing, then toggles between typing and watching.
	// Sending leaves typing for watching, so the user sees the reply while playing; a send in
	// any other mode changes nothing. A close from any mode closes.
	Mode NextMode(Mode now, ModeEvent event) noexcept;
}
