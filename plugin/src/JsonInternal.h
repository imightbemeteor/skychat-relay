#pragma once

#include "ChatModel.h"

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

// Core-internal: pulls in nlohmann_json, which only the core's own sources can see.
namespace ClaudeChat::detail
{
  using Json = nlohmann::ordered_json;

  // Compact JSON text; invalid UTF-8 is replaced, so it never throws on bad bytes.
  std::string Dump(const Json& j);

  // The fields a post carries on every transport: role (required string), text, ackId, options (2 to 6 strings).
  // server is left empty. nullopt if j is not an object or has no string role.
  std::optional<PostArgs> PostFromJson(const Json& j);
}
