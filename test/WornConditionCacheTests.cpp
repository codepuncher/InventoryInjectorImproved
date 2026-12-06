#include <catch2/catch_test_macros.hpp>

#include "WornConditionCache.h"

using InventoryInjectorImproved::WornConditionCache;
using InventoryInjectorImproved::WornConditionKey;

TEST_CASE("WornConditionCache stores and returns both bool and value", "[worncache]")
{
	WornConditionCache cache;
	cache.EnterPass();
	cache.Store({ 722, 0x14, 0xAA, 0 }, { true, 4.0 });

	const auto answer = cache.Find({ 722, 0x14, 0xAA, 0 });
	REQUIRE(answer.has_value());
	CHECK(answer->ok);
	CHECK(answer->value == 4.0);
}

TEST_CASE("WornConditionCache key distinguishes function, subject and params", "[worncache]")
{
	WornConditionCache cache;
	cache.EnterPass();
	cache.Store({ 722, 1, 0xAA, 0 }, { true, 1.0 });

	CHECK_FALSE(cache.Find({ 682, 1, 0xAA, 0 }).has_value());
	CHECK_FALSE(cache.Find({ 722, 2, 0xAA, 0 }).has_value());
	CHECK_FALSE(cache.Find({ 722, 1, 0xBB, 0 }).has_value());
	CHECK_FALSE(cache.Find({ 722, 1, 0xAA, 1 }).has_value());
}

TEST_CASE("WornConditionCache a new pass starts empty", "[worncache]")
{
	WornConditionCache cache;
	cache.EnterPass();
	cache.Store({ 722, 1, 0xAA, 0 }, { true, 1.0 });
	cache.ExitPass();
	cache.EnterPass();

	CHECK(cache.Size() == 0);
	CHECK_FALSE(cache.Find({ 722, 1, 0xAA, 0 }).has_value());
}

TEST_CASE("WornConditionCache nested passes clear only at the outermost exit", "[worncache]")
{
	WornConditionCache cache;
	cache.EnterPass();
	cache.EnterPass();
	cache.Store({ 722, 1, 0xAA, 0 }, { true, 1.0 });

	CHECK_FALSE(cache.ExitPass().has_value());
	CHECK(cache.Size() == 1);
	CHECK(cache.InPass());

	CHECK(cache.ExitPass().has_value());
	CHECK(cache.Size() == 0);
	CHECK_FALSE(cache.InPass());
}

TEST_CASE("WornConditionCache ExitPass reports hits and misses", "[worncache]")
{
	WornConditionCache     cache;
	const WornConditionKey key{ 682, 1, 0xAA, 0 };
	cache.EnterPass();
	CHECK_FALSE(cache.Find(key).has_value());
	cache.Store(key, { false, 0.0 });
	CHECK(cache.Find(key).has_value());
	CHECK(cache.Find(key).has_value());

	const auto stats = cache.ExitPass();
	REQUIRE(stats.has_value());
	CHECK(stats->hits == 2);
	CHECK(stats->misses == 1);

	cache.EnterPass();
	const auto next = cache.ExitPass();
	REQUIRE(next.has_value());
	CHECK(next->hits == 0);
	CHECK(next->misses == 0);
}

TEST_CASE("WornConditionCache unbalanced exit is ignored", "[worncache]")
{
	WornConditionCache cache;
	CHECK_FALSE(cache.ExitPass().has_value());

	cache.EnterPass();
	cache.Store({ 722, 1, 0xAA, 0 }, { true, 1.0 });
	CHECK(cache.ExitPass().has_value());
	CHECK(cache.Size() == 0);
	CHECK_FALSE(cache.InPass());
}
