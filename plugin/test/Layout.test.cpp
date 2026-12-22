#include "Layout.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>
#include <vector>

using ClaudeChat::Line;
using ClaudeChat::WrapSpans;
using ClaudeChat::Md::Span;

namespace
{
  float Measure10(const Span&, std::string_view text)
  {
    return 10.0f * static_cast<float>(text.size());
  }

  std::string Text(const Line& l)
  {
    std::string s;
    for (const auto& r : l.runs) {
      s += r.text;
    }
    return s;
  }

  std::vector<Line> Wrap(std::vector<Span> spans, float width)
  {
    return WrapSpans(spans, width, Measure10);
  }

  std::vector<Line> WrapText(const std::string& t, float width)
  {
    return Wrap({ Span{ t } }, width);
  }
}

TEST_CASE("Layout: greedy break at spaces drops the space at the break")
{
  const auto lines = WrapText("aaa bbb ccc", 75.0f);
  REQUIRE(lines.size() == 2);
  CHECK(Text(lines[0]) == "aaa bbb");
  CHECK(Text(lines[1]) == "ccc");
}

TEST_CASE("Layout: pieces of one span merge, runs are contiguous")
{
  Span a{ "aa " }, b{ "bb" }, c{ " cc" };
  b.bold = true;
  const auto lines = Wrap({ a, b, c }, 1000.0f);
  REQUIRE(lines.size() == 1);
  REQUIRE(lines[0].runs.size() == 3);
  CHECK(lines[0].runs[0].x == 0.0f);
  CHECK(lines[0].runs[1].x == 30.0f);
  CHECK(lines[0].runs[2].x == 50.0f);
  CHECK(lines[0].runs[1].span == 1);
}

TEST_CASE("Layout: newline forces a break")
{
  const auto lines = WrapText("a\nb", 1000.0f);
  REQUIRE(lines.size() == 2);
  CHECK(Text(lines[0]) == "a");
  CHECK(Text(lines[1]) == "b");
}

TEST_CASE("Layout: a long word breaks by character")
{
  const auto lines = WrapText("abcdefghij", 35.0f);
  REQUIRE(lines.size() == 4);
  CHECK(Text(lines[0]) == "abc");
  CHECK(Text(lines[1]) == "def");
  CHECK(Text(lines[2]) == "ghi");
  CHECK(Text(lines[3]) == "j");
}

TEST_CASE("Layout: no line splits inside a UTF-8 character")
{
  const auto lines = WrapText("\xC3\xA9\xC3\xA9\xC3\xA9", 25.0f);
  REQUIRE(lines.size() >= 2);
  std::string all;
  for (const auto& l : lines) {
    const auto t = Text(l);
    CHECK(t.size() % 2 == 0);
    all += t;
  }
  CHECK(all == "\xC3\xA9\xC3\xA9\xC3\xA9");
}

TEST_CASE("Layout: width 0 and negative terminate with non-empty lines")
{
  for (float w : { 0.0f, -5.0f }) {
    const auto lines = WrapText("ab cd", w);
    REQUIRE(!lines.empty());
    for (const auto& l : lines) {
      CHECK(!l.runs.empty());
    }
  }
}

TEST_CASE("Layout: a path in a table-cell width never overflows")
{
  const auto lines = WrapText("C:\\Games\\Modding\\NS3", 40.0f);
  REQUIRE(lines.size() > 1);
  for (const auto& l : lines) {
    for (const auto& r : l.runs) {
      CHECK(r.width <= 40.0f);
    }
  }
}

TEST_CASE("Layout: a word may cross span boundaries")
{
  Span a{ "xx bo" }, b{ "ld" };
  b.bold = true;
  const auto lines = Wrap({ a, b }, 45.0f);
  REQUIRE(lines.size() == 2);
  CHECK(Text(lines[0]) == "xx");
  CHECK(Text(lines[1]) == "bold");
  CHECK(lines[1].runs.size() == 2);
}
