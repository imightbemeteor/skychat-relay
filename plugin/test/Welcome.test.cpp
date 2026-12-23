#include "Welcome.h"

#include "Command.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace SkyChat;

TEST_CASE("the help lists the hotkey, Esc and every command with its short form")
{
  const auto rows = HelpRows("Ctrl+F9", true);
  REQUIRE(rows.size() == 2 + kCommands.size());
  CHECK(rows[0].key == "Ctrl+F9");
  CHECK(rows[0].what == "open or hide this window");
  CHECK(rows[1].key == "Esc");
  for (std::size_t i = 0; i < kCommands.size(); ++i) {
    CHECK(rows[2 + i].key == kCommands[i].name);
    CHECK(rows[2 + i].shortForm == kCommands[i].shortForm);
    CHECK_FALSE(rows[2 + i].what.empty());
    CHECK(ParseCommand(rows[2 + i].key) == kCommands[i].command);
    CHECK(ParseCommand(rows[2 + i].shortForm) == kCommands[i].command);
  }
}

TEST_CASE("a hotkey that cannot hide the window is not said to")
{
  CHECK(HelpRows("Shift+0x10", false)[0].what == "open this window");
}

TEST_CASE("the welcome says how to connect, and once connected how to talk")
{
  const auto mentions = [](bool connected, std::string_view text) {
    return std::ranges::any_of(WelcomeLines(connected), [&](std::string_view line) { return line.contains(text); });
  };
  CHECK(mentions(false, "/skychat:connect"));
  CHECK(mentions(false, "Allow"));
  CHECK_FALSE(mentions(true, "/skychat:connect"));
  CHECK(mentions(true, "press Enter"));
  CHECK(mentions(true, "permission"));
}
