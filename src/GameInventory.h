#pragma once

#include "InventoryWalk.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace InventoryInjectorImproved::InventoryWalk
{
	class GameInventory
	{
	public:
		using Object = RE::TESBoundObject*;
		using Entry = RE::InventoryEntryData*;
		using List = RE::ExtraDataList*;

		explicit GameInventory(RE::InventoryChanges& a_changes);

		[[nodiscard]] std::vector<Object>      UniqueBaseObjects() const;
		[[nodiscard]] std::vector<Entry>       Entries() const;
		[[nodiscard]] static bool              IsLeveledList(Object a_object);
		[[nodiscard]] bool                     HasBaseContainer() const;
		[[nodiscard]] std::int32_t             BaseCount(Object a_object) const;
		[[nodiscard]] bool                     InBase(Object a_object) const;
		[[nodiscard]] Entry                    FirstEntry(Object a_object) const;
		[[nodiscard]] static Object            ObjectOf(Entry a_entry);
		[[nodiscard]] static std::int32_t      CountDelta(Entry a_entry);
		[[nodiscard]] static std::vector<List> ListsOf(Entry a_entry);
		static std::int32_t                    Normalize(Entry a_entry);
		[[nodiscard]] static bool              IsStackable(List a_list);
		[[nodiscard]] static std::int32_t      CountOf(List a_list);
		[[nodiscard]] static bool              IsLeveled(List a_list);
		[[nodiscard]] bool                     CopiesAllLists(Entry a_entry) const;

	private:
		RE::InventoryChanges*             _changes;
		RE::TESContainer*                 _container;
		std::unordered_map<Object, Entry> _firstEntries;
	};

	using GameWalk = Walk<GameInventory>;
	using GameAnswer = GameWalk::Result;

	[[nodiscard]] RE::InventoryEntryData* Build(const GameAnswer& a_answer);

	/**
	 * The game's lookup allocates its entries under heap context 0x62.
	 */
	class HeapContextScope
	{
	public:
		HeapContextScope();
		~HeapContextScope();
		HeapContextScope(const HeapContextScope&) = delete;
		HeapContextScope(HeapContextScope&&) = delete;
		HeapContextScope& operator=(const HeapContextScope&) = delete;
		HeapContextScope& operator=(HeapContextScope&&) = delete;

	private:
		RE::TLSData*  _tls;
		std::uint32_t _saved;
	};
}
