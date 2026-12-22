#include "Working.h"

#include <array>
#include <numeric>
#include <string_view>

namespace ClaudeChat
{
  namespace
  {
    // Mostly one word, in Claude Code's own style ("Thinking..."). Changed 2026-11-29 at the user's
    // request: the Shout words cut to the three best known, a few longer jokes kept, the rest
    // one-word game actions. The size comes from the list, so no entry can be left empty.
    constexpr auto kVerbs = std::to_array<std::string_view>({
        // Claude Code's own.
        "Thinking",
        "Clauding",
        "Pondering",
        "Cogitating",
        "Percolating",
        "Ruminating",
        "Noodling",
        "Musing",
        "Contemplating",
        "Mulling it over",
        "Reticulating splines",
        // Skyrim actions.
        "Enchanting",
        "Disenchanting",
        "Smithing",
        "Smelting",
        "Tempering",
        "Tanning",
        "Lockpicking",
        "Pickpocketing",
        "Sneaking",
        "Brewing",
        "Cooking",
        "Mining",
        "Woodcutting",
        "Harvesting",
        "Bartering",
        "Persuading",
        "Intimidating",
        "Bribing",
        "Looting",
        "Questing",
        "Exploring",
        "Tracking",
        "Training",
        "Studying",
        "Meditating",
        "Praying to Talos",
        "Praying to Mara",
        "Praying to Kynareth",
        "Praying to Akatosh",
        "Accepting the Warrior Stone",
        "Accepting the Mage Stone",
        "Accepting the Thief Stone",
        "Accepting the Lover Stone",
        "Conjuring",
        "Summoning",
        "Soul-trapping",
        "Fast-travelling",
        "Waiting",
        "Shouting",
        "Thu'uming",
        // The best-known Shouts.
        "Fus Ro Dah'ing",
        "Yol Toor Shul'ing",
        "Wuld Nah Kest'ing",
        // A few longer jokes.
        "Taking an arrow to the knee",
        "Stealing a sweetroll",
        "Consulting the Greybeards",
        "Conversing (at length) with Paarthurnax",
        "Climbing 7,000 steps",
    });

    using Order = std::array<std::size_t, kVerbs.size()>;

    // A small, fixed generator (splitmix64), so an order depends only on its seed.
    std::uint64_t Mix(std::uint64_t x) noexcept
    {
      x += 0x9E3779B97F4A7C15ull;
      x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
      x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
      return x ^ (x >> 31);
    }

    // The verb order for one pass through the list: a Fisher-Yates shuffle seeded by the turn's
    // seed and the pass. A pass never starts with the verb the one before it ended on.
    Order PassOrder(std::uint32_t seed, std::size_t pass) noexcept
    {
      Order order;
      std::iota(order.begin(), order.end(), std::size_t{ 0 });
      std::uint64_t state = (static_cast<std::uint64_t>(seed) << 32) ^ pass;
      for (std::size_t i = order.size() - 1; i > 0; --i) {
        state = Mix(state);
        std::swap(order[i], order[static_cast<std::size_t>(state % (i + 1))]);
      }
      if (pass > 0 && order.front() == PassOrder(seed, pass - 1).back()) {
        std::swap(order[0], order[1]);
      }
      return order;
    }
  }

  WorkingParts Working(int64_t elapsedMs, std::uint32_t seed)
  {
    const auto ms = elapsedMs < 0 ? 0 : elapsedMs;
    const auto step = static_cast<std::size_t>(ms / kWorkingVerbMs);
    const auto verb = kVerbs[PassOrder(seed, step / kVerbs.size())[step % kVerbs.size()]];
    WorkingParts parts;
    parts.verb = verb;
    parts.dots.assign(static_cast<std::size_t>((ms / kWorkingDotMs) % 4), '.');
    parts.seconds = "(" + std::to_string(ms / 1000) + "s)";
    return parts;
  }

  std::size_t WorkingVerbCount() noexcept
  {
    return kVerbs.size();
  }
}
