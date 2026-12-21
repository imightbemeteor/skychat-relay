#pragma once

#include <filesystem>

namespace ClaudeChat
{
	// Reads `[Connection]` `ConfirmConnection` (true/false, 1/0, yes/no, on/off; any case) from an INI file.
	// Missing, unreadable or not understood gives true. Never throws.
	bool LoadConfirmConnection(const std::filesystem::path& ini);
}
