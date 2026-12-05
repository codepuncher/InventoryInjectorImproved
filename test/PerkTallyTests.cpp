#include <catch2/catch_test_macros.hpp>

#include "PerkTally.h"

#include <cstdint>

using InventoryInjectorImproved::EntryPointKey;
using InventoryInjectorImproved::PerkTally;

TEST_CASE("PerkTally sums calls per key", "[perktally]")
{
	PerkTally tally;
	tally.Add(7, 100);
	tally.Add(7, 50);
	tally.Add(9, 30);

	const auto top = tally.Top(10);
	REQUIRE(top.size() == 2);
	CHECK(top[0].key == 7);
	CHECK(top[0].count == 2);
	CHECK(top[0].ns == 150);
	CHECK(top[1].key == 9);
	CHECK(top[1].count == 1);
	CHECK(top[1].ns == 30);
}

TEST_CASE("PerkTally Top orders by time and keeps the limit", "[perktally]")
{
	PerkTally tally;
	tally.Add(1, 10);
	tally.Add(2, 40);
	tally.Add(3, 40);
	tally.Add(4, 20);

	const auto top = tally.Top(3);
	REQUIRE(top.size() == 3);
	CHECK(top[0].key == 2);
	CHECK(top[1].key == 3);
	CHECK(top[2].key == 4);
}

TEST_CASE("PerkTally Total and Clear", "[perktally]")
{
	PerkTally tally;
	CHECK(tally.Empty());
	tally.Add(1, 10);
	tally.Add(2, 15);
	tally.Add(2, 5);

	const auto total = tally.Total();
	CHECK(total.count == 3);
	CHECK(total.ns == 30);

	tally.Clear();
	CHECK(tally.Empty());
	CHECK(tally.Top(5).empty());
}

TEST_CASE("EntryPointKey keeps the entry point and owner apart", "[perktally]")
{
	const std::uint64_t key = EntryPointKey(60, 0x14);
	CHECK(key >> 32 == 60);
	CHECK((key & 0xFFFFFFFF) == 0x14);
	CHECK(EntryPointKey(8, 0x14) != EntryPointKey(60, 0x14));
}
