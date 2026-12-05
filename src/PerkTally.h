#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace InventoryInjectorImproved
{
	struct TallyRow
	{
		std::uint64_t key{ 0 };
		std::uint32_t count{ 0 };
		std::int64_t  ns{ 0 };
	};

	class PerkTally
	{
	public:
		void Add(std::uint64_t a_key, std::int64_t a_nanoseconds)
		{
			auto& row = _rows[a_key];
			row.key = a_key;
			row.count += 1;
			row.ns += a_nanoseconds;
		}

		[[nodiscard]] bool Empty() const { return _rows.empty(); }

		[[nodiscard]] TallyRow Total() const
		{
			TallyRow total;
			for (const auto& [key, row] : _rows) {
				total.count += row.count;
				total.ns += row.ns;
			}

			return total;
		}

		[[nodiscard]] std::vector<TallyRow> Top(std::size_t a_limit) const
		{
			std::vector<TallyRow> rows;
			rows.reserve(_rows.size());
			for (const auto& [key, row] : _rows) {
				rows.push_back(row);
			}
			std::ranges::sort(rows, [](const TallyRow& a_lhs, const TallyRow& a_rhs) {
				return a_lhs.ns != a_rhs.ns ? a_lhs.ns > a_rhs.ns : a_lhs.key < a_rhs.key;
			});
			if (rows.size() > a_limit) {
				rows.resize(a_limit);
			}

			return rows;
		}

		void Clear() { _rows.clear(); }

	private:
		std::unordered_map<std::uint64_t, TallyRow> _rows;
	};

	[[nodiscard]] inline std::uint64_t EntryPointKey(std::uint32_t a_entryPoint, std::uint32_t a_ownerFormID)
	{
		return (static_cast<std::uint64_t>(a_entryPoint) << 32U) | a_ownerFormID;
	}
}
