#pragma once

#include <array>
#include <optional>
#include <string_view>

namespace SkyChat
{
  // What the player can type in the chat window for the window itself. These never reach the agent.
  enum class Command
  {
    Close,
    Return,
    Disconnect,
    Help
  };

  struct CommandInfo
  {
    Command command;
    std::string_view name;
    std::string_view shortForm;
    std::string_view what; // for the help
  };

  inline constexpr std::array kCommands{
    CommandInfo{ Command::Close, "/close", "/c", "hide this window" },
    CommandInfo{ Command::Return, "/return", "/r", "back to the game, chat stays visible" },
    CommandInfo{ Command::Disconnect, "/disconnect", "/d", "end the connection" },
    CommandInfo{ Command::Help, "/help", "/?", "show this list again" },
  };

  // The command, if the text is nothing but its name or short form (any case, space around it
  // allowed). Everything else, other slash commands included, is a message: nullopt.
  std::optional<Command> ParseCommand(std::string_view text);
}
