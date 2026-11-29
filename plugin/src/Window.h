#pragma once

#include "Bridge.h"
#include "ChatModel.h"
#include "Hotkey.h"

namespace ClaudeChat::Window
{
	// SKSEMenuFramework::IsInstalled(): the framework DLL is present under Data/SKSE/Plugins.
	// Never throws.
	bool FrameworkInstalled();

	// Registers the chat window with SKSE Menu Framework (closed). Call at kPostLoad or later: the
	// framework header caches each function it looks up on first use, so an earlier call would
	// cache a null. `model` and `bridge` must outlive the game. `hotkey` also switches the window
	// from typing to watching, read from inside it on the key-up. Also registers a HUD element that,
	// with the window's render, cancels the framework's pause and blur while typing. Returns false
	// if the framework lacks an export the window needs or gave no window.
	bool Install(ChatModel& model, Bridge& bridge, const HotkeyConfig& hotkey);

	// The framework window's own IsOpen flag (false before Install). Any thread; never throws.
	bool IsOpen();

	// Opens the window for typing, or asks a watching window to switch to typing. Ignored while
	// typing: the input sink sees no keys then, and the window reads the hotkey itself. Called by
	// the hotkey's input sink (main thread); a second toggle within 300 ms of the last one is ignored.
	void Toggle();
}
