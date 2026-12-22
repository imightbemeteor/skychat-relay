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
		Escape,  // Escape was pressed while typing
		Close,   // the window was closed (the title bar's X, or the game shutting the overlay)
	};

	// The next window mode for an event. keepTyping is the window's "Keep typing" setting.
	// The hotkey opens a closed window for typing, then toggles between typing and watching.
	// Sending leaves typing for watching, so the user sees the reply while playing; with
	// keepTyping it stays in typing, for the next message. Escape closes from typing; with
	// keepTyping, where sending no longer leads to watching, it goes to watching instead.
	// A send or an Escape in any other mode changes nothing. A close from any mode closes.
	Mode NextMode(Mode now, ModeEvent event, bool keepTyping) noexcept;
}
