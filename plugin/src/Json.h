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

	// options is read only if it is an array of 2 to 6 strings; anything else gives none.
	// Never throws. nullopt for malformed JSON, a non-object, a missing/non-string role, or a
	// missing, non-string or empty server.
	std::optional<PostArgs> ParsePost(std::string_view json);

	// {"accepted":"..."}
	std::string PostResultJson(std::string_view acceptedServer);
}
