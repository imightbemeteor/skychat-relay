#include "Placement.h"

#include <catch2/catch_test_macros.hpp>

using ClaudeChat::FitPlacement;
using ClaudeChat::FormatPlacement;
using ClaudeChat::ParsePlacement;
using ClaudeChat::Placement;
using ClaudeChat::PlacementSaver;

TEST_CASE("a written placement reads back")
{
  const auto back = ParsePlacement(FormatPlacement(Placement{ 120.0f, -40.0f, 900.0f, 650.0f }));
  REQUIRE(back);
  CHECK(back->x == 120.0f);
  CHECK(back->y == -40.0f);
  CHECK(back->width == 900.0f);
  CHECK(back->height == 650.0f);
}

TEST_CASE("comments, any key case, CRLF and a UTF-8 BOM are tolerated")
{
  const auto p = ParsePlacement("\xEF\xBB\xBF; note\r\n[window]\r\nx = 1\r\ny=2\r\n# c\r\nWIDTH = 3.5\r\nheight = 4\r\n");
  REQUIRE(p);
  CHECK(p->width == 3.5f);
}

TEST_CASE("a missing key, a bad number, another section or a zero size gives nothing")
{
  CHECK_FALSE(ParsePlacement(""));
  CHECK_FALSE(ParsePlacement("[Window]\nX = 1\nY = 2\nWidth = 3\n"));
  CHECK_FALSE(ParsePlacement("[Window]\nX = 1\nY = abc\nWidth = 3\nHeight = 4\n"));
  CHECK_FALSE(ParsePlacement("[Other]\nX = 1\nY = 2\nWidth = 3\nHeight = 4\n"));
  CHECK_FALSE(ParsePlacement("[Window]\nX = 1\nY = 2\nWidth = 0\nHeight = 4\n"));
}

TEST_CASE("a placement is fitted onto a smaller screen")
{
  const auto p = FitPlacement(Placement{ 3000.0f, -50.0f, 4000.0f, 500.0f }, 0.0f, 0.0f, 1920.0f, 1080.0f);
  CHECK(p.width == 1920.0f);
  CHECK(p.x == 0.0f);
  CHECK(p.y == 0.0f);
  CHECK(p.height == 500.0f);
  const auto q = FitPlacement(Placement{ 1800.0f, 1000.0f, 400.0f, 300.0f }, 0.0f, 0.0f, 1920.0f, 1080.0f);
  CHECK(q.x == 1520.0f);
  CHECK(q.y == 780.0f);
}

TEST_CASE("the saver writes once a change has settled, not during a drag")
{
  PlacementSaver saver{ Placement{ 0, 0, 100, 100 } };
  CHECK_FALSE(saver.Observe(Placement{ 0, 0, 100, 100 }, 0));
  CHECK_FALSE(saver.Observe(Placement{ 10, 0, 100, 100 }, 100));
  CHECK_FALSE(saver.Observe(Placement{ 20, 0, 100, 100 }, 400));
  CHECK_FALSE(saver.Observe(Placement{ 20, 0, 100, 100 }, 899));
  CHECK(saver.Observe(Placement{ 20, 0, 100, 100 }, 900));
  CHECK_FALSE(saver.Observe(Placement{ 20, 0, 100, 100 }, 5000));
}

TEST_CASE("with nothing on disk the first placement seen is written once it settles")
{
  PlacementSaver saver{ std::nullopt };
  CHECK_FALSE(saver.Observe(Placement{ 5, 5, 50, 50 }, 0));
  CHECK(saver.Observe(Placement{ 5, 5, 50, 50 }, 500));
  CHECK_FALSE(saver.Observe(Placement{ 5, 5, 50, 50 }, 1000));
}

TEST_CASE("moving back to the written placement before it settles writes nothing")
{
  PlacementSaver saver{ Placement{ 0, 0, 100, 100 } };
  CHECK_FALSE(saver.Observe(Placement{ 30, 0, 100, 100 }, 0));
  CHECK_FALSE(saver.Observe(Placement{ 0, 0, 100, 100 }, 200));
  CHECK_FALSE(saver.Observe(Placement{ 0, 0, 100, 100 }, 2000));
}

TEST_CASE("a file with a key this build does not know still gives its placement")
{
  // A whole file as a build with a KeepTyping setting wrote it.
  const auto p = ParsePlacement("; Written by ClaudeChat: where the chat window was last left, and its Keep typing box.\n"
                                "; Delete it to recentre the window and untick the box.\n"
                                "[Window]\nX = 120\nY = 80\nWidth = 900\nHeight = 650\nKeepTyping = true\n");
  REQUIRE(p);
  CHECK(p->x == 120.0f);
  CHECK(p->y == 80.0f);
  CHECK(p->width == 900.0f);
  CHECK(p->height == 650.0f);
}
