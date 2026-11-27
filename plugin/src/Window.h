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
	// cache a null. `model` and `bridge` must outlive the game. `hotkey` also closes the window from
	// inside it. Returns false if the framework gave no window.
	bool Install(ChatModel& model, Bridge& bridge, const HotkeyConfig& hotkey);

	// The framework window's own IsOpen flag (false before Install). Any thread; never throws.
	bool IsOpen();

	// Opens the window, or asks it to close if it is open. Called by the hotkey's input sink (main
	// thread); a second toggle within 300 ms of the last one is ignored.
	void Toggle();
}
