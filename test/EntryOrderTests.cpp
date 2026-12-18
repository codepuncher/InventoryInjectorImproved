#include "EntryOrder.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <utility>
#include <vector>

using InventoryInjectorImproved::EntryOrder::LowerBound;
using InventoryInjectorImproved::EntryOrder::ObjectFacts;
using InventoryInjectorImproved::EntryOrder::Position;
using InventoryInjectorImproved::EntryOrder::PositionOf;
using InventoryInjectorImproved::EntryOrder::Probe;

namespace
{
	ObjectFacts BaseOnly(std::int32_t a_baseIndex)
	{
		return { .inBase = true, .baseCount = 1, .baseIndex = a_baseIndex };
	}

	ObjectFacts BaseWithEntry(std::int32_t a_baseCount, std::int32_t a_countDelta)
	{
		return { .inBase = true, .hasEntry = true, .baseCount = a_baseCount, .countDelta = a_countDelta, .baseIndex = 3, .changesIndex = 7 };
	}
}

TEST_CASE("an object only in the base container is listed from the base", "[entryorder]")
{
	CHECK(PositionOf(BaseOnly(4)) == Position{ .fromChanges = false, .index = 4 });
}

TEST_CASE("a base object with a change that keeps items is listed from the base", "[entryorder]")
{
	CHECK(PositionOf(BaseWithEntry(2, -1)) == Position{ .fromChanges = false, .index = 3 });
}

TEST_CASE("a base object whose change removes every item is listed from the changes", "[entryorder]")
{
	CHECK(PositionOf(BaseWithEntry(2, -2)) == Position{ .fromChanges = true, .index = 7 });
}

TEST_CASE("a base object with a zero base count and a change is listed from the changes", "[entryorder]")
{
	CHECK(PositionOf(BaseWithEntry(0, 3)) == Position{ .fromChanges = true, .index = 7 });
}

TEST_CASE("a leveled first extra list moves a base object to the changes", "[entryorder]")
{
	auto facts = BaseWithEntry(1, 1);
	facts.firstListLeveled = true;
	CHECK(PositionOf(facts) == Position{ .fromChanges = true, .index = 7 });
}

TEST_CASE("leveled list base objects are never listed from the base", "[entryorder]")
{
	auto facts = BaseOnly(0);
	facts.leveledList = true;
	CHECK_FALSE(PositionOf(facts).has_value());
}

TEST_CASE("an object in neither list has no position", "[entryorder]")
{
	CHECK_FALSE(PositionOf(ObjectFacts{}).has_value());
}

TEST_CASE("base positions sort before changes positions", "[entryorder]")
{
	CHECK(Position{ .fromChanges = false, .index = 900 } < Position{ .fromChanges = true, .index = 0 });
}

TEST_CASE("LowerBound finds the first index that is not before the target", "[entryorder]")
{
	const std::vector<int> keys{ 1, 2, 2, 5, 5, 5, 8 };
	const auto             probeFor = [&](int a_target) {
		return [&keys, a_target](std::int32_t a_index) {
			if (std::cmp_greater_equal(a_index, keys.size())) {
				return Probe::NotBefore;
			}

			return keys[static_cast<std::size_t>(a_index)] < a_target ? Probe::Before : Probe::NotBefore;
		};
	};
	CHECK(LowerBound(10, probeFor(5)) == 3);
	CHECK(LowerBound(10, probeFor(1)) == 0);
	CHECK(LowerBound(10, probeFor(9)) == 7);
	CHECK(LowerBound(7, probeFor(9)) == 7);
}

TEST_CASE("LowerBound gives up on an unknown probe", "[entryorder]")
{
	CHECK_FALSE(LowerBound(16, [](std::int32_t) { return Probe::Unknown; }).has_value());
}

TEST_CASE("LowerBound over an empty range is zero", "[entryorder]")
{
	CHECK(LowerBound(0, [](std::int32_t) { return Probe::Unknown; }) == 0);
}
