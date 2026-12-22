#include "Placement.h"

#include <catch2/catch_test_macros.hpp>

using ClaudeChat::FitPlacement;
using ClaudeChat::FormatWindowFile;
using ClaudeChat::ParseKeepTyping;
using ClaudeChat::ParsePlacement;
using ClaudeChat::Placement;
using ClaudeChat::PlacementSaver;

TEST_CASE("a written placement reads back")
{
	const auto back = ParsePlacement(FormatWindowFile(Placement{ 120.0f, -40.0f, 900.0f, 650.0f }, false));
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

TEST_CASE("keep typing is off when it is missing")
{
	CHECK_FALSE(ParseKeepTyping(""));
	CHECK_FALSE(ParseKeepTyping("[Window]\nX = 1\nY = 2\nWidth = 3\nHeight = 4\n"));
	CHECK_FALSE(ParseKeepTyping("KeepTyping = true\n"));
	CHECK_FALSE(ParseKeepTyping("[Other]\nKeepTyping = true\n"));
	CHECK_FALSE(ParseKeepTyping("[Window]\n; KeepTyping = true\n"));
}

TEST_CASE("keep typing is off when the value is not understood, on for true or 1 in any case")
{
	CHECK_FALSE(ParseKeepTyping("[Window]\nKeepTyping =\n"));
	CHECK_FALSE(ParseKeepTyping("[Window]\nKeepTyping = yes please\n"));
	CHECK_FALSE(ParseKeepTyping("[Window]\nKeepTyping = false\n"));
	CHECK_FALSE(ParseKeepTyping("[Window]\nKeepTyping = 0\n"));
	CHECK(ParseKeepTyping("[Window]\nKeepTyping = 1\n"));
	CHECK(ParseKeepTyping("\xEF\xBB\xBF[window]\r\nkeeptyping = TRUE\r\n"));
}

TEST_CASE("the window file round-trips keep typing and the placement together")
{
	for (const bool keepTyping : { false, true }) {
		CAPTURE(keepTyping);
		const auto text = FormatWindowFile(Placement{ 1.0f, 2.0f, 300.0f, 400.0f }, keepTyping);
		CHECK(ParseKeepTyping(text) == keepTyping);
		const auto placement = ParsePlacement(text);
		REQUIRE(placement);
		CHECK(placement->x == 1.0f);
		CHECK(placement->height == 400.0f);
	}
}

TEST_CASE("keep typing reads even when the placement is unusable")
{
	const auto text = "[Window]\nX = abc\nKeepTyping = true\n";
	CHECK(ParseKeepTyping(text));
	CHECK_FALSE(ParsePlacement(text));
}
