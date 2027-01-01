#include <catch2/catch_test_macros.hpp>

#include "ItemCardFields.h"

using InventoryInjectorImproved::DescribeMismatch;
using InventoryInjectorImproved::ItemCardFields;
using InventoryInjectorImproved::RoundRating;

TEST_CASE("RoundRating rounds half up to a whole number", "[itemcard]")
{
	CHECK(RoundRating(0.0F) == 0);
	CHECK(RoundRating(12.49F) == 12);
	CHECK(RoundRating(12.5F) == 13);
	CHECK(RoundRating(12.99F) == 13);
}

TEST_CASE("DescribeMismatch is empty for equal cards", "[itemcard]")
{
	const ItemCardFields fields{ .type = 1, .count = 2, .value = 30, .weight = 1.5, .stolen = true, .armor = 20, .hasEffects = false };

	CHECK(DescribeMismatch(fields, fields).empty());
}

TEST_CASE("DescribeMismatch names each differing field with both values", "[itemcard]")
{
	const ItemCardFields mine{ .type = 2, .value = 30, .damage = 12, .poisoned = false };
	const ItemCardFields game{ .type = 2, .value = 31, .damage = 12, .poisoned = true };

	CHECK(DescribeMismatch(mine, game) == "value 30 against 31, poisoned 0 against 1");
}

TEST_CASE("DescribeMismatch reports a field only one card has", "[itemcard]")
{
	const ItemCardFields mine{ .type = 1 };
	const ItemCardFields game{ .type = 1, .warmth = 27 };

	CHECK(DescribeMismatch(mine, game) == "warmth none against 27");
}
