#include "Working.h"

#include <array>
#include <numeric>
#include <string_view>

namespace ClaudeChat
{
  namespace
  {
    // In Claude Code's own style ("Thinking..."): its own words, then Skyrim's, in groups. The user
    // picked them, last on 2026-12-22. The size comes from the list, so no entry can be left empty.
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
        "Conjuring",
        "Summoning",
        "Soul-trapping",
        "Shouting",
        "Thu'uming",
        "Seeking a Standing Stone",
        // The Nine Divines.
        "Asking Akatosh for time",
        "Keeping Arkay's cycle",
        "Admiring Dibella",
        "Consulting Julianos",
        "Riding Kynareth's wind",
        "Wearing Mara's amulet",
        "Dodging Stendarr's Vigil",
        "Shouting with Talos",
        "Haggling for Zenithar",
        // The Daedric Princes.
        "Returning Azura's Star",
        "Betraying for Boethiah",
        "Dealing with Clavicus Vile",
        "Reading Hermaeus Mora's books",
        "Hunting with Hircine",
        "Sorting for Jyggalag",
        "Keeping Malacath's code",
        "Reforging Mehrunes' Razor",
        "Heeding Mephala",
        "Cleansing Meridia's temple",
        "Avoiding Molag Bal",
        "Dining with Namira",
        "Owing Nocturnal",
        "Inhaling Peryite's fumes",
        "Drinking with Sanguine",
        "Tea time with Sheogorath",
        "Dreaming of Vaermina",
        // The Companions.
        "Drinking at Jorrvaskr",
        "Howling with the Circle",
        "Reforging Wuuthrad",
        // The College of Winterhold.
        "Practicing wards with Tolfdir",
        "Returning Urag's books",
        "Poking the Eye of Magnus",
        // The Thieves Guild.
        "Running jobs for Brynjolf",
        "Fencing goods with Tonilia",
        "Chasing Mercer Frey",
        // The Dark Brotherhood.
        "Performing the Black Sacrament",
        "Listening to the Night Mother",
        "Hailing Sithis",
        // The Imperial Legion.
        "Reporting to Legate Rikke",
        "Saluting General Tullius",
        "Holding Solitude",
        // The Stormcloaks.
        "Marching with Ulfric",
        "Strategizing with Galmar",
        "Holding Windhelm",
        // The Dawnguard.
        "Reporting to Isran",
        "Borrowing Sorine's crossbow",
        "Armoring Gunmar's trolls",
        // The Volkihar vampires.
        "Joining Harkon's court",
        "Adventuring with Serana",
        "Avoiding sunlight",
        // The Blades.
        "Arguing with Delphine",
        "Deciphering Alduin's Wall",
        "Moving into Sky Haven Temple",
        // The Thalmor.
        "Crashing Elenwen's party",
        "Stealing Thalmor dossiers",
        "Reviewing the White-Gold Concordat",
        // The best-known Shouts.
        "Fus Ro Dah'ing",
        "Yol Toor Shul'ing",
        "Wuld Nah Kest'ing",
        // A few longer jokes.
        "Taking an arrow to the knee",
        "Stealing a sweetroll",
        "Consulting the Greybeards",
        "Conversing--at length--with Paarthurnax",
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
    parts.seconds = "(" + std::to_string(ms / 1000) + "s)";
    return parts;
  }

  std::size_t WorkingVerbCount() noexcept
  {
    return kVerbs.size();
  }
}
