#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace InventoryInjectorImproved
{
	struct WornConditionKey
	{
		std::uint16_t  function{ 0 };
		std::uintptr_t subject{ 0 };
		std::uintptr_t param1{ 0 };
		std::uintptr_t param2{ 0 };

		bool operator==(const WornConditionKey&) const = default;
	};

	struct WornConditionAnswer
	{
		bool   ok{ false };
		double value{ 0.0 };
	};

	struct WornPassStats
	{
		std::uint32_t hits{ 0 };
		std::uint32_t misses{ 0 };
	};

	class WornConditionCache
	{
	public:
		void EnterPass() { ++_depth; }

		std::optional<WornPassStats> ExitPass()
		{
			if (_depth == 0) {
				return std::nullopt;
			}
			if (--_depth > 0) {
				return std::nullopt;
			}
			const WornPassStats stats = _stats;
			_entries.clear();
			_stats = {};

			return stats;
		}

		[[nodiscard]] bool InPass() const { return _depth > 0; }

		std::optional<WornConditionAnswer> Find(const WornConditionKey& a_key)
		{
			const auto it = std::ranges::find(_entries, a_key, &Entry::first);
			if (it == _entries.end()) {
				++_stats.misses;

				return std::nullopt;
			}
			++_stats.hits;

			return it->second;
		}

		void Store(const WornConditionKey& a_key, WornConditionAnswer a_answer) { _entries.emplace_back(a_key, a_answer); }

		[[nodiscard]] std::size_t Size() const { return _entries.size(); }

	private:
		using Entry = std::pair<WornConditionKey, WornConditionAnswer>;

		std::vector<Entry> _entries;
		WornPassStats      _stats;
		std::uint32_t      _depth{ 0 };
	};
}
