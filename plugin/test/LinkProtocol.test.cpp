#include "LinkProtocol.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

using namespace ClaudeChat;
using namespace ClaudeChat::LinkProtocol;

namespace
{
  nlohmann::json ParseLine(const std::string& line)
  {
    REQUIRE(!line.empty());
    CHECK(line.back() == '\n');
    CHECK(line.find('\n') == line.size() - 1);
    const auto j = nlohmann::json::parse(line, nullptr, false);
    REQUIRE_FALSE(j.is_discarded());
    return j;
  }
}

TEST_CASE("hello parses the name")
{
  const auto l = ParseClientLine(R"({"type":"hello","protocol":1,"name":"Claude \u00e9"})");
  REQUIRE(l);
  REQUIRE(std::holds_alternative<Hello>(*l));
  CHECK(std::get<Hello>(*l).name == "Claude \xC3\xA9");
}

TEST_CASE("hello with protocol 2 is rejected")
{
  CHECK_FALSE(ParseClientLine(R"({"type":"hello","protocol":2,"name":"x"})"));
  CHECK_FALSE(ParseClientLine(R"({"type":"hello","protocol":"1","name":"x"})"));
  CHECK_FALSE(ParseClientLine(R"({"type":"hello","name":"x"})"));
  CHECK_FALSE(ParseClientLine(R"({"type":"hello","protocol":1})"));
  CHECK_FALSE(ParseClientLine(R"({"type":"hello","protocol":1,"name":3})"));
}

TEST_CASE("post parses role text options ackId")
{
  const auto l = ParseClientLine(R"({"type":"post","role":"assistant","text":"hi","options":["a","b"],"ackId":7})");
  REQUIRE(l);
  REQUIRE(std::holds_alternative<PostArgs>(*l));
  const auto& p = std::get<PostArgs>(*l);
  CHECK(p.role == "assistant");
  CHECK(p.text == "hi");
  CHECK(p.options == std::vector<std::string>{ "a", "b" });
  CHECK(p.ackId == 7);
  CHECK(p.server.empty());

  const auto s = ParseClientLine(R"({"type":"post","role":"status","options":["only"],"ackId":"7"})");
  REQUIRE(s);
  const auto& q = std::get<PostArgs>(*s);
  CHECK(q.text.empty());
  CHECK(q.options.empty());
  CHECK_FALSE(q.ackId);

  CHECK_FALSE(ParseClientLine(R"({"type":"post","text":"x"})"));
  CHECK_FALSE(ParseClientLine(R"({"type":"post","role":3})"));
}

// Carried over from the removed ParsePost tests: the same PostFromJson rules on the pipe's post line.
TEST_CASE("post reads ackId only as an int and options only as 2 to 6 strings")
{
  for (const char* bad : { R"("7")", "1.5", "99999999999" }) {
    CAPTURE(bad);
    const auto l = ParseClientLine(std::string{ R"({"type":"post","role":"status","ackId":)" } + bad + "}");
    REQUIRE(l);
    CHECK_FALSE(std::get<PostArgs>(*l).ackId);
  }
  for (const char* bad : { R"("a")", R"(["a"])", R"(["a","b","c","d","e","f","g"])", R"(["a",1])" }) {
    CAPTURE(bad);
    const auto l = ParseClientLine(std::string{ R"({"type":"post","role":"assistant","text":"t","options":)" } + bad + "}");
    REQUIRE(l);
    CHECK(std::get<PostArgs>(*l).options.empty());
    CHECK(std::get<PostArgs>(*l).text == "t");
  }
  const auto six = ParseClientLine(R"({"type":"post","role":"assistant","options":["a","b","c","d","e","f"]})");
  REQUIRE(six);
  CHECK(std::get<PostArgs>(*six).options.size() == 6);
}

TEST_CASE("bye parses")
{
  const auto l = ParseClientLine(R"({"type":"bye"})");
  REQUIRE(l);
  CHECK(std::holds_alternative<Bye>(*l));
}

TEST_CASE("garbage, arrays and unknown types give nullopt")
{
  for (const char* bad : { "", "{not json", "[1,2]", "\"hello\"", "42", "null", "{}", R"({"type":3})", R"({"type":"nope"})",
           R"({"role":"status"})", "\xFF\xFE" }) {
    CHECK_FALSE(ParseClientLine(bad));
  }
}

TEST_CASE("LineBuffer joins split lines")
{
  LineBuffer b;
  CHECK(b.Feed("ab").empty());
  CHECK(b.Feed("c\nde").size() == 1);
  const auto lines = b.Feed("f\n\ng\nh");
  REQUIRE(lines.size() == 3);
  CHECK(lines[0] == "def");
  CHECK(lines[1].empty());
  CHECK(lines[2] == "g");
  const auto rest = b.Feed("\n");
  REQUIRE(rest.size() == 1);
  CHECK(rest[0] == "h");
  CHECK_FALSE(b.Overflowed());

  // Byte by byte gives the same lines.
  LineBuffer c;
  std::vector<std::string> all;
  for (const char ch : std::string{ "one\ntwo\n" }) {
    for (auto& l : c.Feed(std::string_view{ &ch, 1 })) {
      all.push_back(std::move(l));
    }
  }
  CHECK(all == std::vector<std::string>{ "one", "two" });
}

TEST_CASE("LineBuffer overflows at 65537 bytes")
{
  {
    LineBuffer b;
    const auto lines = b.Feed(std::string(kMaxLine, 'x') + "\n");
    REQUIRE(lines.size() == 1);
    CHECK(lines[0].size() == kMaxLine);
    CHECK_FALSE(b.Overflowed());
  }
  {
    LineBuffer b;
    CHECK(b.Feed(std::string(kMaxLine, 'x')).empty());
    CHECK_FALSE(b.Overflowed());
    CHECK(b.Feed("x").empty());
    CHECK(b.Overflowed());
    CHECK(b.Feed("ok\n").empty());
  }
  {
    LineBuffer b;
    CHECK(b.Feed(std::string(kMaxLine + 1, 'x') + "\nnext\n").empty());
    CHECK(b.Overflowed());
  }
}

TEST_CASE("MessageLine marks a choice")
{
  const auto plain = ParseLine(MessageLine({ 3, "hi", 99 }));
  CHECK(plain["type"] == "message");
  CHECK(plain["id"] == 3);
  CHECK(plain["text"] == "hi");
  CHECK(plain["sentAt"] == 99);
  CHECK_FALSE(plain.contains("choice"));

  const auto choice = ParseLine(MessageLine({ 4, "a", 1, true }));
  CHECK(choice["choice"] == true);
}

TEST_CASE("HelloLine names each state")
{
  const std::pair<State, const char*> states[] = { { State::Waiting, "waiting" }, { State::Allowed, "allowed" },
    { State::Refused, "refused" }, { State::Replaced, "replaced" } };
  for (const auto& [state, name] : states) {
    const auto j = ParseLine(HelloLine(state, 4242));
    CHECK(j["type"] == "hello");
    CHECK(j["protocol"] == 1);
    CHECK(j["state"] == name);
    CHECK(j["gamePid"] == 4242);
  }
  CHECK(ParseLine(ClosingLine())["type"] == "closing");
}

TEST_CASE("lines survive bad UTF-8 in text")
{
  const auto j = ParseLine(MessageLine({ 1, "a\xFF\xC3 b\n\"\\\x01", 1 }));
  CHECK(j["text"].is_string());
  CHECK(j["id"] == 1);
}
