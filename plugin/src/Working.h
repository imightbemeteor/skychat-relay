#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace ClaudeChat
{
  // The line shown under the history while Claude is working, after Claude Code's own: a Skyrim
  // verb that changes every few seconds and the seconds so far, e.g. "Consulting the Greybeards (12s)".
  // Printable ASCII only (see the test). Tuned in game 2026-11-29: 4 s was too fast, 8 s a touch slow.
  inline constexpr int64_t kWorkingVerbMs = 6000;

  struct WorkingParts
  {
    std::string verb;    // "Consulting the Greybeards"
    std::string seconds; // "(12s)"
  };

  // elapsedMs: since the work began. seed: shuffles the verbs, so each turn has its own order; every
  // verb shows once before any repeats, and none shows twice in a row.
  WorkingParts Working(int64_t elapsedMs, std::uint32_t seed);
  std::size_t WorkingVerbCount() noexcept;
}
