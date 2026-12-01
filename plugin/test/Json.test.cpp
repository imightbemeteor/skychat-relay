#include "Json.h"

#include <catch2/catch_test_macros.hpp>

using namespace ClaudeChat;

TEST_CASE("MessageJson escapes quotes, backslashes, newlines and control characters and keeps UTF-8")
{
	CHECK(MessageJson(1, "a\"b\\c\nd \xC3\xA9", 5) == "{\"id\":1,\"text\":\"a\\\"b\\\\c\\nd \xC3\xA9\",\"sentAt\":5}");
	CHECK(MessageJson(2, std::string_view{ "\x01\t", 2 }, 0) == R"({"id":2,"text":"\u0001\t","sentAt":0})");
}

TEST_CASE("MessageJson replaces invalid UTF-8 instead of throwing")
{
	std::string out;
	REQUIRE_NOTHROW(out = MessageJson(1, "a\xFF" "b", 1));
	CHECK(out.starts_with(R"({"id":1,"text":"a)"));
	CHECK(out.find("b\"") != std::string::npos);
}

TEST_CASE("ParsePost reads role, text, ackId and server; ackId is optional")
{
	auto p = ParsePost(R"({"role":"assistant","text":"hi \u00e9","ackId":7,"server":"s1"})");
	REQUIRE(p);
	CHECK(p->role == "assistant");
	CHECK(p->text == "hi \xC3\xA9");
	CHECK(p->ackId == 7);
	CHECK(p->server == "s1");

	p = ParsePost(R"({"role":"status","text":"ready","server":"s1"})");
	REQUIRE(p);
	CHECK_FALSE(p->ackId);

	p = ParsePost(R"({"role":"status","ackId":"7","server":"s1"})");
	REQUIRE(p);
	CHECK(p->text.empty());
	CHECK_FALSE(p->ackId);

	p = ParsePost(R"({"role":"status","ackId":1.5,"server":"s1"})");
	REQUIRE(p);
	CHECK_FALSE(p->ackId);
	p = ParsePost(R"({"role":"status","ackId":99999999999,"server":"s1"})");
	REQUIRE(p);
	CHECK_FALSE(p->ackId);
}

TEST_CASE("ParsePost of malformed JSON or a missing role returns nullopt")
{
	CHECK_FALSE(ParsePost("{not json"));
	CHECK_FALSE(ParsePost(""));
	CHECK_FALSE(ParsePost("[1,2]"));
	CHECK_FALSE(ParsePost(R"({"text":"x","server":"s1"})"));
	CHECK_FALSE(ParsePost(R"({"role":3,"server":"s1"})"));
}

TEST_CASE("ParsePost of a missing, empty or non-string server returns nullopt")
{
	// An instance id of "" could otherwise take the accepted slot.
	CHECK_FALSE(ParsePost(R"({"role":"status","text":"ready"})"));
	CHECK_FALSE(ParsePost(R"({"role":"status","text":"ready","server":""})"));
	CHECK_FALSE(ParsePost(R"({"role":"status","text":"ready","server":5})"));
	CHECK_FALSE(ParsePost(R"({"role":"assistant","text":"hi","server":null})"));
}

TEST_CASE("PostResultJson wraps the accepted id")
{
	CHECK(PostResultJson("abc") == R"({"accepted":"abc"})");
}

TEST_CASE("ParsePost reads options only as 2 to 6 strings")
{
	const auto base = [](const std::string& opts) {
		return R"({"role":"assistant","text":"t","server":"S","options":)" + opts + "}";
	};
	const auto ok = ParsePost(base(R"(["a","b"])"));
	REQUIRE(ok);
	CHECK(ok->options.size() == 2);
	for (const char* bad : { R"("a")", R"(["a"])", R"(["a","b","c","d","e","f","g"])", R"(["a",1])" }) {
		const auto p = ParsePost(base(bad));
		REQUIRE(p);
		CHECK(p->options.empty());
		CHECK(p->text == "t");
	}
}

TEST_CASE("MessageJson adds choice only when true")
{
	CHECK(MessageJson(1, "x", 5, true).find("\"choice\":true") != std::string::npos);
	CHECK(MessageJson(1, "x", 5).find("choice") == std::string::npos);
}
