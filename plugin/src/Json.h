#pragma once

#include "ChatModel.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ClaudeChat
{
	// {"id":..,"text":..,"sentAt":..} plus "choice":true for a clicked option; valid JSON for any byte string (bad UTF-8 is replaced).
	std::string MessageJson(int id, std::string_view text, int64_t sentAt, bool choice = false);
}
