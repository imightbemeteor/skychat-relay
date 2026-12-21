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

TEST_CASE("MessageJson adds choice only when true")
{
	CHECK(MessageJson(1, "x", 5, true).find("\"choice\":true") != std::string::npos);
	CHECK(MessageJson(1, "x", 5).find("choice") == std::string::npos);
}
