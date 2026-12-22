#include "Version.h"

#include <catch2/catch_test_macros.hpp>

#include <regex>
#include <string>

TEST_CASE("VersionString is major.minor.patch")
{
  const std::string version{ ClaudeChat::VersionString() };
  CHECK(std::regex_match(version, std::regex{ R"(\d+\.\d+\.\d+)" }));
}
