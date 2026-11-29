#pragma once

#include <cstdint>
#include <filesystem>
#include <string_view>

namespace ClaudeChat
{
	// The key that toggles the chat window. Game-free so it can be unit-tested.
	struct HotkeyConfig
	{
		uint32_t key{ 0x44 };  // DirectInput scan code; 0x44 is F10
		enum Modifier { None, Shift, Ctrl, Alt } modifier{ Shift };
	};

	// Reads `[Hotkey]` `Key` (hex `0x42` or decimal, 1..255) and `Modifier` (none, shift, ctrl, alt;
	// any case) from an INI file. Each setting that is missing or unparseable keeps its default, so a
	// missing or unreadable file gives Shift+F10. Never throws.
	HotkeyConfig LoadHotkey(const std::filesystem::path& ini);

	std::string_view ModifierName(HotkeyConfig::Modifier modifier);
}
