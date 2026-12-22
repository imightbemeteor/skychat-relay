#pragma once

#include "ChatModel.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// The line protocol of the named pipe the plugin serves: UTF-8 JSON, one object per line, '\n' terminated.
namespace ClaudeChat::LinkProtocol
{
  inline constexpr int kProtocol = 1;
  inline constexpr std::size_t kMaxLine = 65536;

  struct Hello
  {
    std::string name;
  };
  struct Bye
  {};
  using ClientLine = std::variant<Hello, PostArgs, Bye>;

  // Never throws. nullopt for malformed JSON, a non-object, an unknown type, a hello whose protocol is not
  // kProtocol or that has no string name, or a post without a string role. A parsed post has an empty server.
  std::optional<ClientLine> ParseClientLine(std::string_view line);

  enum class State
  {
    Waiting,
    Allowed,
    Refused,
    Replaced
  };

  // Each returns one complete line ending in '\n'; valid JSON for any byte string (bad UTF-8 is replaced).
  std::string HelloLine(State state, uint32_t gamePid);
  std::string MessageLine(const Outgoing& msg);
  std::string ClosingLine();

  // Splits a byte stream into lines.
  class LineBuffer
  {
  public:
    // Appends bytes; returns the complete lines (without '\n'). Sets Overflowed() when a line passes
    // kMaxLine; after that Feed returns nothing.
    std::vector<std::string> Feed(std::string_view bytes);
    bool Overflowed() const { return _overflowed; }

  private:
    std::string _partial;
    bool _overflowed = false;
  };
}
