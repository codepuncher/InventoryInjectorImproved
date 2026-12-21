#pragma once

#include <algorithm>
#include <compare>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

namespace InventoryInjectorImproved::BarterRowDiff
{
	struct Row
	{
		std::uint32_t formID{ 0 };
		std::uint32_t count{ 0 };
		std::uint32_t filterFlag{ 0 };
		std::string   name;

		auto operator<=>(const Row&) const = default;
	};

	struct Diff
	{
		std::vector<Row> missing;
		std::vector<Row> extra;
	};

	[[nodiscard]] inline Diff Compare(std::vector<Row> a_updated, std::vector<Row> a_rebuilt)
	{
		std::ranges::sort(a_updated);
		std::ranges::sort(a_rebuilt);
		Diff diff;
		std::ranges::set_difference(a_rebuilt, a_updated, std::back_inserter(diff.missing));
		std::ranges::set_difference(a_updated, a_rebuilt, std::back_inserter(diff.extra));

		return diff;
	}
}
