#include "SoftWrap.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

using ClaudeChat::SoftWrap;

namespace
{
  // A fake font: every byte is 10 px wide, so width 75 fits 7 characters.
  float Measure10(std::string_view text)
  {
    return 10.0f * static_cast<float>(text.size());
  }

  // The draft buffer as the window's input callback sees it: every edit is followed by a
  // Reflow, the way the callback runs it.
  struct Draft
  {
    SoftWrap wrap;
    std::string buf;
    float width = 75.0f;
    SoftWrap::Measure measure = Measure10;

    bool Reflow() { return wrap.Reflow(std::span<char>(buf.data(), buf.size()), width, measure); }

    // Types text one character at a time starting at offset at.
    void Type(std::string_view text, std::size_t at)
    {
      for (const char c : text) {
        buf.insert(at++, 1, c);
        Reflow();
        CHECK(buf.size() == wrap.Unwrap(buf).size());
      }
    }

    void TypeAtEnd(std::string_view text)
    {
      for (const char c : text) {
        Type(std::string_view(&c, 1), buf.size());
      }
    }

    // One edit that inserts several characters at once (a paste).
    void Paste(std::string_view text, std::size_t at)
    {
      buf.insert(at, text);
      Reflow();
    }

    void Erase(std::size_t at, std::size_t count)
    {
      buf.erase(at, count);
      Reflow();
    }

    std::string Unwrap() const { return wrap.Unwrap(buf); }
  };
}

TEST_CASE("typing wraps at the last space before the width")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  CHECK(d.buf == "aaa bbb\nccc");
  CHECK(d.Unwrap() == "aaa bbb ccc");
}

TEST_CASE("typing at the start re-flows and keeps the length")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  REQUIRE(d.buf == "aaa bbb\nccc");
  d.Type("zz ", 0);
  CHECK(d.buf == "zz aaa\nbbb ccc");
  CHECK(d.Unwrap() == "zz aaa bbb ccc");
  CHECK(d.buf.size() == d.Unwrap().size());
}

TEST_CASE("typing in the middle re-flows")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  d.Type("x", 4); // "aaa xbbb ccc"
  CHECK(d.buf == "aaa\nxbbb\nccc");
  CHECK(d.Unwrap() == "aaa xbbb ccc");
}

TEST_CASE("deleting the character before a soft break leaves no stray line break")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  REQUIRE(d.buf == "aaa bbb\nccc");
  d.Erase(6, 1);
  CHECK(d.buf == "aaa bb\nccc");
  CHECK(d.Unwrap() == "aaa bb ccc");
  CHECK(d.Unwrap().find('\n') == std::string::npos);
}

TEST_CASE("deleting a soft break or across one joins the words")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  REQUIRE(d.buf == "aaa bbb\nccc");
  d.Erase(7, 1); // the soft break itself: "aaa bbbccc"
  CHECK(d.Unwrap() == "aaa bbbccc");
  CHECK(d.buf == "aaa\nbbbccc");

  Draft e;
  e.TypeAtEnd("aaa bbb ccc");
  e.Erase(5, 4); // "bb\nc" selected and deleted: "aaa bcc"
  CHECK(e.buf == "aaa bcc");
  CHECK(e.Unwrap() == "aaa bcc");
}

TEST_CASE("a hard break stays")
{
  Draft d;
  d.TypeAtEnd("aa\nbb");
  CHECK(d.buf == "aa\nbb");
  CHECK(d.Unwrap() == "aa\nbb");

  d.TypeAtEnd(" cc dd ee"); // the second line wraps, the hard break stays
  CHECK(d.buf == "aa\nbb cc\ndd ee");
  CHECK(d.Unwrap() == "aa\nbb cc dd ee");
}

TEST_CASE("line breaks in pasted text are hard")
{
  Draft d;
  d.Paste("x\ny z", 0);
  CHECK(d.buf == "x\ny z");
  CHECK(d.Unwrap() == "x\ny z");

  Draft e;
  e.TypeAtEnd("aaa bbb ccc");
  e.Paste("x\ny z", e.buf.size());
  CHECK(e.buf == "aaa bbb\ncccx\ny z");
  CHECK(e.Unwrap() == "aaa bbb cccx\ny z");
}

TEST_CASE("a word wider than the width is not broken")
{
  Draft d;
  d.Paste("abcdefghijkl", 0);
  CHECK(d.buf == "abcdefghijkl");
  CHECK(d.Unwrap() == "abcdefghijkl");

  Draft e;
  e.TypeAtEnd("abcdefghijkl mn op"); // the next break comes at the first space after it
  CHECK(e.buf == "abcdefghijkl\nmn op");
  CHECK(e.Unwrap() == "abcdefghijkl mn op");

  Draft f;
  f.TypeAtEnd("aa abcdefghijkl");
  CHECK(f.buf == "aa\nabcdefghijkl");
  CHECK(f.Unwrap() == "aa abcdefghijkl");
}

TEST_CASE("a wider box turns the soft break back into a space")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  REQUIRE(d.buf == "aaa bbb\nccc");
  d.width = 200.0f;
  CHECK(d.Reflow());
  CHECK(d.buf == "aaa bbb ccc");
  CHECK(d.Unwrap() == "aaa bbb ccc");

  d.width = 75.0f;
  CHECK(d.Reflow());
  CHECK(d.buf == "aaa bbb\nccc");
}

TEST_CASE("an undo restoring an older wrapped buffer gets its soft breaks back")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  REQUIRE(d.buf == "aaa bbb\nccc");
  d.Type("zz ", 0);
  REQUIRE(d.buf == "zz aaa\nbbb ccc");
  d.buf = "aaa bbb\nccc"; // Ctrl+Z puts the earlier buffer back whole
  CHECK_FALSE(d.Reflow());
  CHECK(d.buf == "aaa bbb\nccc");
  CHECK(d.Unwrap() == "aaa bbb ccc");
}

TEST_CASE("a multi-step undo goes back through earlier states")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  REQUIRE(d.buf == "aaa bbb\nccc");
  d.Type("zz ", 0);
  REQUIRE(d.buf == "zz aaa\nbbb ccc");
  d.TypeAtEnd(" ddd eee");
  REQUIRE(d.buf == "zz aaa\nbbb ccc\nddd eee");

  d.buf = "zz aaa\nbbb ccc";
  d.Reflow();
  CHECK(d.buf == "zz aaa\nbbb ccc");
  CHECK(d.Unwrap() == "zz aaa bbb ccc");

  d.buf = "aaa bbb\nccc";
  d.Reflow();
  CHECK(d.buf == "aaa bbb\nccc");
  CHECK(d.Unwrap() == "aaa bbb ccc");

  // The undo may also put back a text as it stood before a re-flow: an edit's input.
  Draft e;
  e.TypeAtEnd("aaa bbb ccc");
  e.Type("zz ", 0);
  e.TypeAtEnd(" ddd eee");
  REQUIRE(e.buf == "zz aaa\nbbb ccc\nddd eee");
  e.buf = "zaaa bbb\nccc"; // "aaa bbb\nccc" with the first 'z' typed, before its re-flow
  e.Reflow();
  CHECK(e.buf == "zaaa\nbbb ccc");
  CHECK(e.Unwrap() == "zaaa bbb ccc");
}

TEST_CASE("a replaced buffer's own line breaks are hard")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  REQUIRE(d.buf == "aaa bbb\nccc");
  d.buf = "qq\nrr ss tt uu"; // not derived from the wrapped text by one edit
  d.Reflow();
  CHECK(d.buf == "qq\nrr ss\ntt uu");
  CHECK(d.Unwrap() == "qq\nrr ss tt uu");
  CHECK(d.buf.size() == d.Unwrap().size());
}

TEST_CASE("Clear drops the soft breaks")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  REQUIRE(d.buf == "aaa bbb\nccc");
  d.wrap.Clear();
  d.buf = "aaa bbb\nccc"; // a new draft, pasted, with a hard break at the same place
  d.Reflow();
  CHECK(d.buf == "aaa bbb\nccc");
  CHECK(d.Unwrap() == "aaa bbb\nccc");
}

TEST_CASE("nothing changed costs nothing")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  int calls = 0;
  d.measure = [&calls](std::string_view text) {
    ++calls;
    return Measure10(text);
  };
  CHECK_FALSE(d.Reflow());
  CHECK(calls == 0);
  CHECK(d.buf == "aaa bbb\nccc");
}

TEST_CASE("Reflow returns whether a byte changed")
{
  Draft d;
  d.buf = "aaa bbb";
  CHECK_FALSE(d.Reflow());
  d.buf = "aaa bbb ccc";
  CHECK(d.Reflow());
  CHECK(d.buf == "aaa bbb\nccc");
}

TEST_CASE("Unwrap on an edited buffer only replaces soft offsets that hold line breaks")
{
  Draft d;
  d.TypeAtEnd("aaa bbb ccc");
  REQUIRE(d.buf == "aaa bbb\nccc");
  CHECK(d.wrap.Unwrap("aaa bbbXccc") == "aaa bbbXccc");
  CHECK(d.wrap.Unwrap("aaa") == "aaa");
}

TEST_CASE("an empty draft is fine")
{
  Draft d;
  CHECK_FALSE(d.Reflow());
  CHECK(d.Unwrap().empty());
  d.TypeAtEnd("aaa bbb ccc");
  d.Erase(0, d.buf.size());
  CHECK(d.buf.empty());
  d.TypeAtEnd("xx");
  CHECK(d.Unwrap() == "xx");
}
