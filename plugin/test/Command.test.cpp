#include "Command.h"

#include <catch2/catch_test_macros.hpp>

using SkyChat::Command;
using SkyChat::ParseCommand;

TEST_CASE("each command is known by its name and its short form")
{
  CHECK(ParseCommand("/close") == Command::Close);
  CHECK(ParseCommand("/c") == Command::Close);
  CHECK(ParseCommand("/return") == Command::Return);
  CHECK(ParseCommand("/r") == Command::Return);
  CHECK(ParseCommand("/disconnect") == Command::Disconnect);
  CHECK(ParseCommand("/d") == Command::Disconnect);
  CHECK(ParseCommand("/help") == Command::Help);
  CHECK(ParseCommand("/?") == Command::Help);
}

TEST_CASE("case and the space around a command do not matter")
{
  CHECK(ParseCommand("  /Close \n") == Command::Close);
  CHECK(ParseCommand("/HELP") == Command::Help);
}

TEST_CASE("anything else is a message for the agent")
{
  for (const char* text : { "", " ", "/", "close", "/return the sword", "/park this", "/clos", "/closed", "/exit", "/e",
           "/ close", "//close", "please /close", "/c\n/r" }) {
    CAPTURE(text);
    CHECK_FALSE(ParseCommand(text));
  }
}
