#include "Working.h"

#include <array>
#include <numeric>
#include <string_view>

namespace ClaudeChat
{
	namespace
	{
		constexpr std::array<std::string_view, 50> kVerbs{
			"Consulting the Greybeards",
			"Tempering steel",
			"Haggling with Belethor",
			"Reading an Elder Scroll",
			"Brewing a potion",
			"Enchanting",
			"Picking a lock",
			"Sneaking",
			"Shouting at the sky",
			"Absorbing a dragon soul",
			"Climbing the 7,000 Steps",
			"Asking Paarthurnax",
			"Smelting ore",
			"Fetching a sweetroll",
			"Filling a soul gem",
			"Studying at the College",
			"Reading a skill book",
			"Taking the carriage",
			"Trading with the caravan",
			"Mining ore",
			"Chopping wood",
			"Waiting out the storm",
			"Sharing mead at the Bannered Mare",
			"Listening to the bard",
			"Praying at a shrine",
			"Gathering nirnroot",
			"Bargaining with a Daedra",
			"Fus Ro Dah'ing",
			// More Shouts, in the same form.
			"Yol Toor Shul'ing",
			"Wuld Nah Kest'ing",
			"Tiid Klo Ul'ing",
			"Feim Zii Gron'ing",
			"Lok Vah Koor'ing",
			"Laas Yah Nir'ing",
			"Od Ah Viing'ing",
			"Zun Haal Viik'ing",
			"Fo Krah Diin'ing",
			"Thu'uming",
			"Learning a word of power",
			"Unrolling a map of Skyrim",
			"Taking an arrow to the knee",
			// Claude Code's own, for the mix.
			"Clauding",
			"Thinking",
			"Pondering",
			"Cogitating",
			"Percolating",
			"Ruminating",
			"Noodling",
			"Mulling it over",
			"Reticulating splines",
		};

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
