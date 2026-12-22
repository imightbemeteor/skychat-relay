#include "Markdown.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace ClaudeChat::Md;

namespace
{
  Document P(std::string_view s)
  {
    auto d = Parse(s);
    REQUIRE(d.has_value());
    return *d;
  }
}

TEST_CASE("Markdown heading and inline styles")
{
  auto d = P("# Title\n\nSome **bold** and *it* and ~~gone~~ and `x` and [l](u)");
  REQUIRE(d.blocks.size() == 2);
  CHECK(d.blocks[0].kind == BlockKind::Heading);
  CHECK(d.blocks[0].headingLevel == 1);
  REQUIRE(d.blocks[0].spans.size() == 1);
  CHECK(d.blocks[0].spans[0].text == "Title");
  auto& s = d.blocks[1].spans;
  CHECK(d.blocks[1].kind == BlockKind::Paragraph);
  REQUIRE(s.size() == 10);
  CHECK(s[0].text == "Some ");
  CHECK(s[1].text == "bold");
  CHECK(s[1].bold);
  CHECK(s[2].text == " and ");
  CHECK(s[3].text == "it");
  CHECK(s[3].italic);
  CHECK(s[5].text == "gone");
  CHECK(s[5].strike);
  CHECK(s[7].text == "x");
  CHECK(s[7].code);
  CHECK(s[9].text == "l");
  CHECK(s[9].link);
  CHECK_FALSE(s[0].bold);
}

TEST_CASE("Markdown nested bullet list")
{
  auto d = P("- a\n  - b\n- c");
  REQUIRE(d.blocks.size() == 3);
  int depths[] = { 1, 2, 1 };
  const char* texts[] = { "a", "b", "c" };
  for (int i = 0; i < 3; ++i) {
    CHECK(d.blocks[i].kind == BlockKind::ListItem);
    CHECK(d.blocks[i].listDepth == depths[i]);
    CHECK_FALSE(d.blocks[i].ordered);
    REQUIRE(d.blocks[i].spans.size() == 1);
    CHECK(d.blocks[i].spans[0].text == texts[i]);
  }
}

TEST_CASE("Markdown ordered list keeps start number")
{
  auto d = P("3. x\n4. y");
  REQUIRE(d.blocks.size() == 2);
  CHECK(d.blocks[0].ordered);
  CHECK(d.blocks[0].number == 3);
  CHECK(d.blocks[1].ordered);
  CHECK(d.blocks[1].number == 4);
}

TEST_CASE("Markdown task list")
{
  auto d = P("- [x] done\n- [ ] todo");
  REQUIRE(d.blocks.size() == 2);
  CHECK(d.blocks[0].task);
  CHECK(d.blocks[0].taskChecked);
  CHECK(d.blocks[1].task);
  CHECK_FALSE(d.blocks[1].taskChecked);
}

TEST_CASE("Markdown fenced code block")
{
  auto d = P("```cpp\nint a;\nint b;\n```");
  REQUIRE(d.blocks.size() == 1);
  CHECK(d.blocks[0].kind == BlockKind::CodeBlock);
  CHECK(d.blocks[0].code == "int a;\nint b;");
}

TEST_CASE("Markdown unclosed fence")
{
  auto d = P("```\nopen fence with no end");
  REQUIRE(d.blocks.size() == 1);
  CHECK(d.blocks[0].kind == BlockKind::CodeBlock);
  CHECK(d.blocks[0].code == "open fence with no end");
}

TEST_CASE("Markdown quote depth")
{
  auto d = P("> q1\n>> q2");
  REQUIRE(d.blocks.size() == 2);
  CHECK(d.blocks[0].kind == BlockKind::Paragraph);
  CHECK(d.blocks[0].quoteDepth == 1);
  CHECK(d.blocks[1].kind == BlockKind::Paragraph);
  CHECK(d.blocks[1].quoteDepth == 2);
}

TEST_CASE("Markdown rule")
{
  auto d = P("a\n\n---\n\nb");
  REQUIRE(d.blocks.size() == 3);
  CHECK(d.blocks[0].kind == BlockKind::Paragraph);
  CHECK(d.blocks[1].kind == BlockKind::Rule);
  CHECK(d.blocks[2].kind == BlockKind::Paragraph);
}

TEST_CASE("Markdown table")
{
  auto d = P("| A | B |\n|---|---|\n| `c` | **d** |");
  REQUIRE(d.blocks.size() == 1);
  CHECK(d.blocks[0].kind == BlockKind::Table);
  REQUIRE(d.blocks[0].rows.size() == 2);
  CHECK(d.blocks[0].rows[0].size() == 2);
  CHECK(d.blocks[0].rows[0][0].spans[0].text == "A");
  CHECK(d.blocks[0].rows[1][0].spans[0].code);
  CHECK(d.blocks[0].rows[1][1].spans[0].bold);
}

TEST_CASE("Markdown raw HTML stays text")
{
  auto d = P("<b>hi</b>");
  REQUIRE(d.blocks.size() == 1);
  CHECK(d.blocks[0].kind == BlockKind::Paragraph);
  REQUIRE(d.blocks[0].spans.size() == 1);
  CHECK(d.blocks[0].spans[0].text == "<b>hi</b>");
}

TEST_CASE("Markdown empty input and soft break")
{
  CHECK(P("").blocks.empty());
  auto d = P("line one\nline two");
  REQUIRE(d.blocks.size() == 1);
  REQUIRE(d.blocks[0].spans.size() == 1);
  CHECK(d.blocks[0].spans[0].text == "line one line two");
}

TEST_CASE("Markdown hard break, entities and loose list paragraphs")
{
  auto d = P("a  \nb &amp; &lt;c&gt; &#65;");
  REQUIRE(d.blocks.size() == 1);
  REQUIRE(d.blocks[0].spans.size() == 1);
  CHECK(d.blocks[0].spans[0].text == "a\nb & <c> A");

  auto l = P("- one\n\n  more\n\n- two");
  REQUIRE(l.blocks.size() == 3);
  CHECK(l.blocks[0].kind == BlockKind::ListItem);
  CHECK(l.blocks[1].kind == BlockKind::Paragraph);
  CHECK(l.blocks[1].listDepth == 1);
  CHECK(l.blocks[2].kind == BlockKind::ListItem);
}
