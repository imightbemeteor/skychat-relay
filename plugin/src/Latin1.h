#pragma once

#include <string>
#include <string_view>

namespace ClaudeChat
{
  // The font atlas has Basic Latin and Latin-1 only. Maps the typographic characters Claude uses
  // (dashes, curly quotes, ellipsis, arrows, checks, box drawing...) to plain stand-ins. ASCII and
  // Latin-1 stay as they are; any other code point and any invalid UTF-8 byte pass through unchanged.
  // keepGreaterEqual leaves U+2265 for a second call: before Markdown is parsed, its ">=" would start a
  // block quote.
  std::string ToLatin1(std::string_view utf8, bool keepGreaterEqual = false);
}
