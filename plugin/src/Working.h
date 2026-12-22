#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace ClaudeChat
{
  // The line shown under the history while Claude is working, after Claude Code's own: a Skyrim
  // verb that changes every few seconds, dots that cycle "", ".", "..", "...", and the seconds so far,
  // e.g. "Consulting the Greybeards.. (12s)". No spinner glyph: the game font has no good one, and
  // its ASCII stand-ins looked poor (tried 2026-11-29). Printable ASCII only (see the test). The
  // window draws the parts separately, with room for three dots, so the seconds never move.
  // Tuned in game 2026-11-29: 4 s and 0.4 s were too fast; 8 s was a touch slow, 0.6 s was right.
  inline constexpr int64_t kWorkingVerbMs = 6000;
  inline constexpr int64_t kWorkingDotMs = 600;

  struct WorkingParts
  {
    std::string verb;    // "Consulting the Greybeards"
    std::string dots;    // "", ".", ".." or "..."
    std::string seconds; // "(12s)"
  };

  // elapsedMs: since the work began. seed: shuffles the verbs, so each turn has its own order; every
  // verb shows once before any repeats, and none shows twice in a row.
  WorkingParts Working(int64_t elapsedMs, std::uint32_t seed);
  std::size_t WorkingVerbCount() noexcept;
}
