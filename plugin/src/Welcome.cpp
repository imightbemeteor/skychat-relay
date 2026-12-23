#include "Welcome.h"

#include "Command.h"

#include <array>

namespace SkyChat
{
  std::vector<HelpRow> HelpRows(std::string_view hotkey, bool hotkeyHides)
  {
    std::vector<HelpRow> rows{
      { std::string{ hotkey }, "", hotkeyHides ? "open or hide this window" : "open this window" },
      { "Esc", "", "back to the game, chat stays visible" },
    };
    for (const auto& info : kCommands) {
      rows.push_back({ std::string{ info.name }, std::string{ info.shortForm }, std::string{ info.what } });
    }
    return rows;
  }

  std::span<const std::string_view> WelcomeLines(bool connected)
  {
    static constexpr std::array<std::string_view, 2> kDisconnected{
      "Chat with your AI agent without leaving Skyrim.",
      "To connect, run /skychat:connect in Claude Code, then click Allow here.",
    };
    static constexpr std::array<std::string_view, 3> kConnected{
      "Chat with your AI agent without leaving Skyrim.",
      "You're connected. Type a message and press Enter.",
      "Claude's permission prompts still appear in Claude Code.",
    };
    if (connected) {
      return kConnected;
    }
    return kDisconnected;
  }
}
