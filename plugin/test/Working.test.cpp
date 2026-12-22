#include "Working.h"

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>

using ClaudeChat::kWorkingVerbMs;
using ClaudeChat::Working;
using ClaudeChat::WorkingVerbCount;

TEST_CASE("the working line is a verb and the elapsed seconds")
{
  const auto parts = Working(12'345, 0);
  CHECK(!parts.verb.empty());
  CHECK(parts.seconds == "(12s)");
}

namespace
{
  std::string Verb(int64_t ms, std::uint32_t seed)
  {
    return Working(ms, seed).verb;
  }
}

TEST_CASE("the verb holds for one verb interval, then changes")
{
  CHECK(Verb(0, 7) == Verb(kWorkingVerbMs - 1, 7));
  CHECK(Verb(0, 7) != Verb(kWorkingVerbMs, 7));
}

TEST_CASE("each pass shows every verb once, and no verb shows twice in a row across passes")
{
  const auto n = static_cast<int64_t>(WorkingVerbCount());
  for (std::uint32_t seed : { 0u, 1u, 12345u, 0xFFFFFFFFu }) {
    for (int64_t pass = 0; pass < 3; ++pass) {
      std::set<std::string> seen;
      for (int64_t i = 0; i < n; ++i) {
        seen.insert(Verb((pass * n + i) * kWorkingVerbMs, seed));
      }
      CHECK(seen.size() == WorkingVerbCount());
    }
    for (int64_t step = 1; step < 3 * n; ++step) {
      CHECK(Verb(step * kWorkingVerbMs, seed) != Verb((step - 1) * kWorkingVerbMs, seed));
    }
  }
}

TEST_CASE("different seeds give different orders, and a seed always gives the same one")
{
  std::string a, b, again;
  for (int64_t i = 0; i < 6; ++i) {
    a += Verb(i * kWorkingVerbMs, 1) + "|";
    b += Verb(i * kWorkingVerbMs, 2) + "|";
    again += Verb(i * kWorkingVerbMs, 1) + "|";
  }
  CHECK(a != b);
  CHECK(a == again);
}

// The framework's font is built from the game's SWF fonts with only the glyph ranges asked for, so
// the line keeps to printable ASCII.
TEST_CASE("every verb is distinct, non-empty, printable ASCII")
{
  std::set<std::string> seen;
  for (std::size_t i = 0; i < WorkingVerbCount(); ++i) {
    const auto parts = Working(static_cast<int64_t>(i) * kWorkingVerbMs, 0);
    const auto line = parts.verb + " " + parts.seconds;
    const auto& verb = parts.verb;
    CHECK(!verb.empty());
    for (const char c : line) {
      CHECK((c >= 0x20 && c < 0x7F));
    }
    seen.insert(verb);
  }
  CHECK(seen.size() == WorkingVerbCount());
}

TEST_CASE("a negative elapsed time (a clock step back) reads as zero")
{
  CHECK(Working(-5'000, 0).verb == Working(0, 0).verb);
  CHECK(Working(-5'000, 0).seconds == "(0s)");
}
