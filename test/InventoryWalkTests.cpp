#include "InventoryWalk.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

using InventoryInjectorImproved::InventoryWalk::Lists;
using InventoryInjectorImproved::InventoryWalk::Walk;

namespace
{
	struct FakeList
	{
		bool         stackable{ false };
		std::int32_t count{ 1 };
		bool         leveled{ false };
	};

	struct FakeEntry
	{
		int                    object{ 0 };
		std::int32_t           delta{ 0 };
		std::vector<FakeList*> lists;
		bool                   copiesAll{ false };
		int                    normalizeCalls{ 0 };
	};

	struct FakeInventory
	{
		using Object = int;
		using Entry = FakeEntry*;
		using List = FakeList*;

		std::vector<std::pair<int, std::int32_t>> base;
		std::vector<FakeEntry*>                   changes;
		bool                                      hasBase{ true };

		[[nodiscard]] std::vector<Object> UniqueBaseObjects() const
		{
			std::vector<Object> objects;
			for (const auto& [object, count] : base) {
				if (std::ranges::find(objects, object) == objects.end()) {
					objects.push_back(object);
				}
			}

			return objects;
		}

		[[nodiscard]] std::vector<Entry> Entries() const { return changes; }

		[[nodiscard]] static bool IsLeveledList(Object a_object) { return a_object < 0; }

		[[nodiscard]] bool HasBaseContainer() const { return hasBase; }

		[[nodiscard]] std::int32_t BaseCount(Object a_object) const
		{
			std::int32_t total = 0;
			for (const auto& [object, count] : base) {
				total += object == a_object ? count : 0;
			}

			return total;
		}

		[[nodiscard]] bool InBase(Object a_object) const
		{
			return std::ranges::any_of(base, [&](const auto& a_item) { return a_item.first == a_object; });
		}

		[[nodiscard]] Entry FirstEntry(Object a_object) const
		{
			const auto it = std::ranges::find_if(changes, [&](const FakeEntry* a_entry) { return a_entry->object == a_object; });

			return it == changes.end() ? nullptr : *it;
		}

		[[nodiscard]] static Object ObjectOf(Entry a_entry) { return a_entry->object; }

		[[nodiscard]] static std::int32_t CountDelta(Entry a_entry) { return a_entry->delta; }

		[[nodiscard]] static std::vector<List> ListsOf(Entry a_entry) { return a_entry->lists; }

		static std::int32_t Normalize(Entry a_entry)
		{
			a_entry->normalizeCalls += 1;

			return static_cast<std::int32_t>(
				std::ranges::count_if(a_entry->lists, [](const FakeList* a_list) { return !a_list->stackable && a_list->count > 0; }));
		}

		[[nodiscard]] static bool IsStackable(List a_list) { return a_list->stackable; }

		[[nodiscard]] static std::int32_t CountOf(List a_list) { return a_list->count; }

		[[nodiscard]] static bool IsLeveled(List a_list) { return a_list->leveled; }

		[[nodiscard]] static bool CopiesAllLists(Entry a_entry) { return a_entry->copiesAll; }
	};

	struct Seen
	{
		int          object;
		std::int32_t count;
		Lists        lists;
		FakeList*    list;

		bool operator==(const Seen&) const = default;
	};

	std::vector<Seen> Drain(FakeInventory& a_inventory)
	{
		Walk              walk{ a_inventory };
		std::vector<Seen> seen;
		while (const auto answer = walk.Next()) {
			seen.push_back({ .object = answer->object, .count = answer->count, .lists = answer->lists, .list = answer->list });
		}

		return seen;
	}
}

TEST_CASE("base objects without a change are listed with their absolute base count", "[inventorywalk]")
{
	FakeInventory inventory;
	inventory.base = { { 1, 2 }, { 2, -3 }, { -7, 1 } };

	CHECK(Drain(inventory) == std::vector<Seen>{ { 1, 2, Lists::None, nullptr }, { 2, 3, Lists::None, nullptr } });
}

TEST_CASE("a base object's per-list entry is capped at its total count", "[inventorywalk]")
{
	FakeList      big{ .count = 9 };
	FakeEntry     entry{ .object = 1, .delta = 3, .lists = { &big } };
	FakeInventory inventory;
	inventory.base = { { 1, 2 } };
	inventory.changes = { &entry };

	CHECK(Drain(inventory) == std::vector<Seen>{ { 1, 5, Lists::One, &big } });
	CHECK(entry.normalizeCalls == 1);
}

TEST_CASE("a base object's per-list entries take the first non-stackable lists, then a plain remainder", "[inventorywalk]")
{
	FakeList      negative{ .count = -4 };
	FakeList      stackable{ .stackable = true };
	FakeList      big{ .count = 7 };
	FakeEntry     entry{ .object = 1, .delta = 3, .lists = { &negative, &stackable, &big } };
	FakeInventory inventory;
	inventory.base = { { 1, 2 } };
	inventory.changes = { &entry };

	CHECK(Drain(inventory) == std::vector<Seen>{ { 1, -4, Lists::One, &negative }, { 1, 2, Lists::StackableBack, nullptr } });
}

TEST_CASE("a base object without per-list entries can shadow the next object", "[inventorywalk]")
{
	FakeList      plain{ .stackable = true };
	FakeList      leveled{ .stackable = true, .leveled = true };
	FakeEntry     entry{ .object = 1, .delta = 2, .lists = { &plain, &leveled }, .copiesAll = true };
	FakeInventory inventory;
	inventory.base = { { 1, 1 }, { 2, 1 } };
	inventory.changes = { &entry };

	CHECK(Drain(inventory) == std::vector<Seen>{ { 1, 3, Lists::AllFront, nullptr } });
}

TEST_CASE("a change whose lists outnumber its count wins the next object's indices", "[inventorywalk]")
{
	FakeList      first{ .count = 2 };
	FakeList      second{ .count = 3 };
	FakeEntry     overlapping{ .object = 1, .delta = 1, .lists = { &first, &second } };
	FakeEntry     shadowed{ .object = 2, .delta = 4 };
	FakeEntry     after{ .object = 3, .delta = 1 };
	FakeInventory inventory;
	inventory.hasBase = false;
	inventory.changes = { &overlapping, &shadowed, &after };

	CHECK(Drain(inventory) == std::vector<Seen>{
								  { 1, 2, Lists::One, &first },
								  { 1, 3, Lists::One, &second },
								  { 3, 1, Lists::StackableBack, nullptr },
							  });
}

TEST_CASE("an index nobody answers ends the walk but still normalizes the rest", "[inventorywalk]")
{
	FakeList      list{ .count = 1 };
	FakeEntry     gap{ .object = 5, .delta = -1 };
	FakeEntry     later{ .object = 6, .delta = 1, .lists = { &list } };
	FakeInventory inventory;
	inventory.base = { { 5, -2 } };
	inventory.changes = { &gap, &later };

	CHECK(Drain(inventory).empty());
	CHECK(later.normalizeCalls == 1);
}

TEST_CASE("stopping early leaves later objects unvisited", "[inventorywalk]")
{
	FakeList      firstList{ .count = 1 };
	FakeList      laterList{ .count = 1 };
	FakeEntry     first{ .object = 1, .delta = 1, .lists = { &firstList } };
	FakeEntry     later{ .object = 2, .delta = 1, .lists = { &laterList } };
	FakeInventory inventory;
	inventory.hasBase = false;
	inventory.changes = { &first, &later };
	Walk walk{ inventory };

	REQUIRE(walk.Next().has_value());
	CHECK(first.normalizeCalls == 1);
	CHECK(later.normalizeCalls == 0);
}

TEST_CASE("a hidden base object and its change are never visited", "[inventorywalk]")
{
	FakeList      list{ .count = 1 };
	FakeEntry     entry{ .object = 1, .delta = 1, .lists = { &list } };
	FakeInventory inventory;
	inventory.base = { { 1, 0 } };
	inventory.changes = { &entry };

	CHECK(Drain(inventory).empty());
	CHECK(entry.normalizeCalls == 0);
}
