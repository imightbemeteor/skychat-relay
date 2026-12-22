#include "Latin1.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using ClaudeChat::ToLatin1;

TEST_CASE("ToLatin1 maps dashes, quotes, ellipsis and arrows")
{
  CHECK(ToLatin1("a \xE2\x80\x94 b \xE2\x80\x93 c") == "a - b - c");
  CHECK(ToLatin1("\xE2\x80\x9Cq\xE2\x80\x9D \xE2\x80\x98s\xE2\x80\x99") == "\"q\" 's'");
  CHECK(ToLatin1("wait\xE2\x80\xA6") == "wait...");
  CHECK(ToLatin1("a \xE2\x86\x92 b \xE2\x86\x90 c") == "a -> b <- c");
}

TEST_CASE("ToLatin1 keeps ASCII and Latin-1 and leaves other code points alone")
{
  CHECK(ToLatin1("caf\xC3\xA9 \xC2\xBB") == "caf\xC3\xA9 \xC2\xBB");
  CHECK(ToLatin1("\xE2\x9C\xBB") == "\xE2\x9C\xBB"); // U+273B stays (renders ?)
  CHECK(ToLatin1("\xFF\xFE ok") == "\xFF\xFE ok");   // invalid bytes pass through
}

TEST_CASE("ToLatin1 maps box drawing")
{
  CHECK(ToLatin1("\xE2\x94\x8C\xE2\x94\x80\xE2\x94\x90") == "+-+");
  CHECK(ToLatin1("\xE2\x94\x82") == "|");
}

TEST_CASE("ToLatin1 maps checks, bullets and spaces")
{
  CHECK(ToLatin1("\xE2\x9C\x93 done \xE2\x80\xA2 x\xE2\x80\x8By") == "[x] done * xy");
}

TEST_CASE("ToLatin1 maps the rest of the table")
{
  CHECK(ToLatin1("\xE2\x88\x92") == "-");
  CHECK(ToLatin1("\xE2\x80\x9A\xE2\x80\x9E") == "'\"");
  CHECK(ToLatin1("\xE2\x86\x94\xE2\x87\x92") == "<->=>");
  CHECK(ToLatin1("\xE2\x89\xA4\xE2\x89\xA5\xE2\x89\xA0\xE2\x89\x88") == "<=>=!=~");
  CHECK(ToLatin1("\xE2\x9C\x94\xE2\x9C\x85") == "[x][x]");
  CHECK(ToLatin1("\xE2\x9C\x97\xE2\x9C\x98\xE2\x9D\x8C") == "xxx");
  CHECK(ToLatin1("a\xE2\x80\x89"
                 "b\xE2\x80\xAF"
                 "c") == "a b c");
  CHECK(ToLatin1("X\xE2\x84\xA2") == "X(TM)");
  CHECK(ToLatin1("\xE2\x95\x90\xE2\x95\x91\xE2\x95\x94") == "-|+");
  CHECK(ToLatin1("\xE2\x94\x84\xE2\x94\x83") == "-|");
}

TEST_CASE("ToLatin1 passes truncated UTF-8 through")
{
  CHECK(ToLatin1("a\xE2\x80") == "a\xE2\x80");
  CHECK(ToLatin1("") == "");
}
