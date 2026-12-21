#include <catch2/catch_test_macros.hpp>

#include "BarterRowDiff.h"

#include <cstdint>

using InventoryInjectorImproved::BarterRowDiff::Compare;
using InventoryInjectorImproved::BarterRowDiff::Row;

namespace
{
	Row MakeRow(std::uint32_t a_formID, std::uint32_t a_count, std::uint32_t a_filterFlag, const char* a_name)
	{
		return { .formID = a_formID, .count = a_count, .filterFlag = a_filterFlag, .name = a_name };
	}
}

TEST_CASE("BarterRowDiff ignores row order", "[barterrows]")
{
	const auto diff = Compare({ MakeRow(1, 2, 0, "a"), MakeRow(3, 1, 1, "b") }, { MakeRow(3, 1, 1, "b"), MakeRow(1, 2, 0, "a") });

	CHECK(diff.missing.empty());
	CHECK(diff.extra.empty());
}

TEST_CASE("BarterRowDiff reports rows only the rebuild has as missing", "[barterrows]")
{
	const auto diff = Compare({ MakeRow(1, 2, 0, "a") }, { MakeRow(1, 2, 0, "a"), MakeRow(3, 1, 1, "b") });

	REQUIRE(diff.missing.size() == 1);
	CHECK(diff.missing.front() == MakeRow(3, 1, 1, "b"));
	CHECK(diff.extra.empty());
}

TEST_CASE("BarterRowDiff reports a changed count as one missing and one extra row", "[barterrows]")
{
	const auto diff = Compare({ MakeRow(1, 3, 0, "a") }, { MakeRow(1, 2, 0, "a") });

	REQUIRE(diff.missing.size() == 1);
	REQUIRE(diff.extra.size() == 1);
	CHECK(diff.missing.front().count == 2);
	CHECK(diff.extra.front().count == 3);
}

TEST_CASE("BarterRowDiff counts duplicate rows", "[barterrows]")
{
	const auto diff = Compare({ MakeRow(1, 1, 0, "a") }, { MakeRow(1, 1, 0, "a"), MakeRow(1, 1, 0, "a") });

	CHECK(diff.missing.size() == 1);
	CHECK(diff.extra.empty());
}
