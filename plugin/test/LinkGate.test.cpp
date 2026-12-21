#include "LinkGate.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace ClaudeChat;
using State = LinkProtocol::State;
using Effects = std::vector<LinkGate::Effect>;

namespace
{
	bool Is(const LinkGate::Effect& e, int conn, State state, bool close)
	{
		return e.conn == conn && e.state == state && e.close == close;
	}
}

TEST_CASE("confirm on: hello is pending, Decide(true) allows it")
{
	LinkGate gate{ true };
	const auto hello = gate.Hello(1, "session one");
	REQUIRE(hello.size() == 1);
	CHECK(Is(hello[0], 1, State::Waiting, false));
	CHECK_FALSE(gate.Allowed());
	REQUIRE(gate.Pending());
	CHECK(gate.Pending()->conn == 1);
	CHECK(gate.Pending()->name == "session one");
	CHECK(gate.Pending()->replaces.empty());

	const auto decided = gate.Decide(true, 1);
	REQUIRE(decided.size() == 1);
	CHECK(Is(decided[0], 1, State::Allowed, false));
	CHECK(gate.Allowed() == 1);
	CHECK_FALSE(gate.Pending());
}

TEST_CASE("confirm on: Decide(false) refuses and closes")
{
	LinkGate gate{ true };
	gate.Hello(1, "a");
	const auto decided = gate.Decide(false, 1);
	REQUIRE(decided.size() == 1);
	CHECK(Is(decided[0], 1, State::Refused, true));
	CHECK_FALSE(gate.Allowed());
	CHECK_FALSE(gate.Pending());
}

TEST_CASE("Decide with no pending request does nothing")
{
	LinkGate gate{ true };
	CHECK(gate.Decide(true, 1).empty());
	CHECK(gate.Decide(false, 1).empty());
	CHECK_FALSE(gate.Allowed());
}

TEST_CASE("a hello while another is allowed is a takeover naming it; Allow replaces the old one")
{
	LinkGate gate{ true };
	gate.Hello(1, "old");
	gate.Decide(true, 1);

	const auto hello = gate.Hello(2, "new");
	REQUIRE(hello.size() == 1);
	CHECK(Is(hello[0], 2, State::Waiting, false));
	REQUIRE(gate.Pending());
	CHECK(gate.Pending()->replaces == "old");
	CHECK(gate.Allowed() == 1);

	const auto decided = gate.Decide(true, 2);
	REQUIRE(decided.size() == 2);
	CHECK(Is(decided[0], 1, State::Replaced, true));
	CHECK(Is(decided[1], 2, State::Allowed, false));
	CHECK(gate.Allowed() == 2);
	CHECK_FALSE(gate.Pending());
}

TEST_CASE("refusing a takeover leaves the old connection allowed")
{
	LinkGate gate{ true };
	gate.Hello(1, "old");
	gate.Decide(true, 1);
	gate.Hello(2, "new");

	const auto decided = gate.Decide(false, 2);
	REQUIRE(decided.size() == 1);
	CHECK(Is(decided[0], 2, State::Refused, true));
	CHECK(gate.Allowed() == 1);
	CHECK_FALSE(gate.Pending());
}

TEST_CASE("second hello while pending refuses the first")
{
	LinkGate gate{ true };
	gate.Hello(1, "first");
	const auto hello = gate.Hello(2, "second");
	REQUIRE(hello.size() == 2);
	CHECK(Is(hello[0], 1, State::Refused, true));
	CHECK(Is(hello[1], 2, State::Waiting, false));
	REQUIRE(gate.Pending());
	CHECK(gate.Pending()->conn == 2);
	CHECK(gate.Pending()->name == "second");
}

TEST_CASE("a second hello while a takeover is pending keeps naming the allowed session")
{
	LinkGate gate{ true };
	gate.Hello(1, "old");
	gate.Decide(true, 1);
	gate.Hello(2, "b");
	const auto hello = gate.Hello(3, "c");
	REQUIRE(hello.size() == 2);
	CHECK(Is(hello[0], 2, State::Refused, true));
	REQUIRE(gate.Pending());
	CHECK(gate.Pending()->conn == 3);
	CHECK(gate.Pending()->replaces == "old");
	CHECK(gate.Allowed() == 1);
}

TEST_CASE("a second hello from the allowed or the pending connection is ignored")
{
	LinkGate gate{ true };
	gate.Hello(1, "a");
	CHECK(gate.Hello(1, "again").empty());
	CHECK(gate.Pending()->name == "a");
	gate.Decide(true, 1);
	CHECK(gate.Hello(1, "again").empty());
	CHECK(gate.Allowed() == 1);
	CHECK_FALSE(gate.Pending());
}

TEST_CASE("closing the pending connection clears the request")
{
	LinkGate gate{ true };
	gate.Hello(1, "a");
	CHECK(gate.Closed(1).empty());
	CHECK_FALSE(gate.Pending());
	CHECK_FALSE(gate.Allowed());
	CHECK(gate.Decide(true, 1).empty());
}

TEST_CASE("session closed while connected frees the gate")
{
	LinkGate gate{ true };
	gate.Hello(1, "old");
	gate.Decide(true, 1);
	CHECK(gate.Closed(1).empty());
	CHECK_FALSE(gate.Allowed());

	gate.Hello(2, "new");
	REQUIRE(gate.Pending());
	CHECK(gate.Pending()->replaces.empty());
	const auto decided = gate.Decide(true, 2);
	REQUIRE(decided.size() == 1);
	CHECK(Is(decided[0], 2, State::Allowed, false));
}

TEST_CASE("the allowed session closing turns a pending takeover into an ordinary request")
{
	LinkGate gate{ true };
	gate.Hello(1, "old");
	gate.Decide(true, 1);
	gate.Hello(2, "new");
	gate.Closed(1);
	REQUIRE(gate.Pending());
	CHECK(gate.Pending()->replaces.empty());
	const auto decided = gate.Decide(true, 2);
	REQUIRE(decided.size() == 1);
	CHECK(Is(decided[0], 2, State::Allowed, false));
}

TEST_CASE("closing an unknown connection changes nothing")
{
	LinkGate gate{ true };
	gate.Hello(1, "a");
	gate.Decide(true, 1);
	gate.Hello(2, "b");
	CHECK(gate.Closed(99).empty());
	CHECK(gate.Allowed() == 1);
	CHECK(gate.Pending()->conn == 2);
}

TEST_CASE("confirm off: hello is allowed at once and replaces any allowed connection")
{
	LinkGate gate{ false };
	const auto first = gate.Hello(1, "a");
	REQUIRE(first.size() == 1);
	CHECK(Is(first[0], 1, State::Allowed, false));
	CHECK(gate.Allowed() == 1);
	CHECK_FALSE(gate.Pending());

	const auto second = gate.Hello(2, "b");
	REQUIRE(second.size() == 2);
	CHECK(Is(second[0], 1, State::Replaced, true));
	CHECK(Is(second[1], 2, State::Allowed, false));
	CHECK(gate.Allowed() == 2);
	CHECK_FALSE(gate.Pending());

	CHECK(gate.Hello(2, "again").empty());
}

TEST_CASE("names go through ToLatin1")
{
	LinkGate gate{ true };
	gate.Hello(1, "a \xE2\x80\x94 b");  // em dash
	CHECK(gate.Pending()->name == "a - b");
}

TEST_CASE("a 200-character name is cut to 60")
{
	LinkGate gate{ true };
	gate.Hello(1, std::string(200, 'x'));
	CHECK(gate.Pending()->name == std::string(60, 'x'));
}

TEST_CASE("Decide for a request other than the one drawn does nothing")
{
	LinkGate gate{ true };
	gate.Hello(1, "first");
	gate.Hello(2, "second");  // took the place of the request the banner drew
	CHECK(gate.Decide(true, 1).empty());
	CHECK(gate.Decide(false, 1).empty());
	CHECK_FALSE(gate.Allowed());
	REQUIRE(gate.Pending());
	CHECK(gate.Pending()->conn == 2);

	const auto decided = gate.Decide(true, 2);
	REQUIRE(decided.size() == 1);
	CHECK(Is(decided[0], 2, State::Allowed, false));
}

TEST_CASE("AllowedName is the allowed session's cleaned name")
{
	LinkGate gate{ false };
	CHECK_FALSE(gate.AllowedName());
	gate.Hello(1, "a \xE2\x80\x94 b");
	CHECK(gate.AllowedName() == "a - b");
	gate.Hello(2, std::string(200, 'y'));
	CHECK(gate.AllowedName() == std::string(60, 'y'));
	gate.Closed(2);
	CHECK_FALSE(gate.AllowedName());
}
