#include "Title.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

using SkyChat::WindowTitle;

namespace
{
  // What ImGui draws of a window's title: everything before the first "##".
  std::string Shown(const std::string& title)
  {
    return title.substr(0, title.find("##"));
  }

  // What ImGui makes the window's ID from: everything from the last "###".
  std::string Id(const std::string& title)
  {
    return title.substr(title.rfind("###"));
  }
}

TEST_CASE("the title says Disconnected, or names the connected session")
{
  CHECK(WindowTitle(std::nullopt) == "SkyChat Relay | Disconnected###SkyChat");
  CHECK(WindowTitle("my-mod \"Fix the quest marker\"") == "SkyChat Relay | my-mod \"Fix the quest marker\"###SkyChat");
}

TEST_CASE("control characters in a name become spaces")
{
  using namespace std::string_view_literals;
  CHECK(WindowTitle("a\0b\nc\x7F"sv) == "SkyChat Relay | a b c ###SkyChat");
}

TEST_CASE("a name with number signs is shown whole and leaves the window's ID alone")
{
  CHECK(Shown(WindowTitle("notes \"## To do\"")) == "SkyChat Relay | notes \"# # To do\"");
  CHECK(Shown(WindowTitle("a ### b")) == "SkyChat Relay | a # # # b");
  CHECK(Shown(WindowTitle("issue #12")) == "SkyChat Relay | issue #12");
  CHECK(Shown(WindowTitle("C#")) == "SkyChat Relay | C# ");
  for (const char* name : { "", "#", "##", "###", "C#", "a ### b", "x###SkyChat", "issue #12" }) {
    CHECK(Id(WindowTitle(name)) == "###SkyChat");
  }
}
