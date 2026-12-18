#pragma once

#include <compare>
#include <cstdint>
#include <optional>

namespace InventoryInjectorImproved::EntryOrder
{
	/**
	 * Where the game's indexed inventory lookup lists an object: base container
	 * objects in container order first, then the remaining changes list entries.
	 */
	struct Position
	{
		bool         fromChanges{ false };
		std::int32_t index{ 0 };

		auto operator<=>(const Position&) const = default;
	};

	struct ObjectFacts
	{
		bool         inBase{ false };
		bool         leveledList{ false };
		bool         hasEntry{ false };
		bool         firstListLeveled{ false };
		std::int32_t baseCount{ 0 };
		std::int32_t countDelta{ 0 };
		std::int32_t baseIndex{ 0 };
		std::int32_t changesIndex{ 0 };
	};

	[[nodiscard]] inline std::optional<Position> PositionOf(const ObjectFacts& a_facts)
	{
		const bool listedFromBase = a_facts.inBase && !a_facts.leveledList &&
		                            (!a_facts.hasEntry || (a_facts.baseCount > 0 && a_facts.countDelta + a_facts.baseCount >= 1 && !a_facts.firstListLeveled));
		if (listedFromBase) {
			return Position{ .fromChanges = false, .index = a_facts.baseIndex };
		}
		if (a_facts.hasEntry) {
			return Position{ .fromChanges = true, .index = a_facts.changesIndex };
		}

		return std::nullopt;
	}

	enum class Probe : std::uint8_t
	{
		Before,
		NotBefore,
		Unknown,
	};

	template <class ProbeFn>
	[[nodiscard]] std::optional<std::int32_t> LowerBound(std::int32_t a_end, ProbeFn a_probe)
	{
		std::int32_t low = 0;
		std::int32_t high = a_end;
		while (low < high) {
			const auto  mid = low + ((high - low) / 2);
			const Probe result = a_probe(mid);
			if (result == Probe::Unknown) {
				return std::nullopt;
			}
			if (result == Probe::Before) {
				low = mid + 1;
				continue;
			}
			high = mid;
		}

		return low;
	}
}
