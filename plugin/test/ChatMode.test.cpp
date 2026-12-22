#include "ChatMode.h"

#include <catch2/catch_test_macros.hpp>

using ClaudeChat::Mode;
using ClaudeChat::ModeEvent;
using ClaudeChat::NextMode;

TEST_CASE("the hotkey opens, then toggles typing and watching, whatever the setting")
{
	for (const bool keepTyping : { false, true }) {
		CAPTURE(keepTyping);
		CHECK(NextMode(Mode::Closed, ModeEvent::Hotkey, keepTyping) == Mode::Typing);
		CHECK(NextMode(Mode::Typing, ModeEvent::Hotkey, keepTyping) == Mode::Watching);
		CHECK(NextMode(Mode::Watching, ModeEvent::Hotkey, keepTyping) == Mode::Typing);
	}
}

TEST_CASE("sending returns to watching")
{
	CHECK(NextMode(Mode::Typing, ModeEvent::Sent, false) == Mode::Watching);
}

TEST_CASE("with keep typing on, sending stays in typing")
{
	CHECK(NextMode(Mode::Typing, ModeEvent::Sent, true) == Mode::Typing);
}

TEST_CASE("a send while watching or closed changes nothing")
{
	for (const bool keepTyping : { false, true }) {
		CAPTURE(keepTyping);
		CHECK(NextMode(Mode::Watching, ModeEvent::Sent, keepTyping) == Mode::Watching);
		CHECK(NextMode(Mode::Closed, ModeEvent::Sent, keepTyping) == Mode::Closed);
	}
}

TEST_CASE("Escape closes from typing")
{
	CHECK(NextMode(Mode::Typing, ModeEvent::Escape, false) == Mode::Closed);
}

TEST_CASE("with keep typing on, Escape goes from typing to watching")
{
	CHECK(NextMode(Mode::Typing, ModeEvent::Escape, true) == Mode::Watching);
}

TEST_CASE("an Escape while watching or closed changes nothing")
{
	for (const bool keepTyping : { false, true }) {
		CAPTURE(keepTyping);
		CHECK(NextMode(Mode::Watching, ModeEvent::Escape, keepTyping) == Mode::Watching);
		CHECK(NextMode(Mode::Closed, ModeEvent::Escape, keepTyping) == Mode::Closed);
	}
}

TEST_CASE("a close from any mode closes, whatever the setting")
{
	for (const bool keepTyping : { false, true }) {
		CAPTURE(keepTyping);
		CHECK(NextMode(Mode::Closed, ModeEvent::Close, keepTyping) == Mode::Closed);
		CHECK(NextMode(Mode::Typing, ModeEvent::Close, keepTyping) == Mode::Closed);
		CHECK(NextMode(Mode::Watching, ModeEvent::Close, keepTyping) == Mode::Closed);
	}
}
