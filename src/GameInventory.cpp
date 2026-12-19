#include "PCH.h"

#include "GameInventory.h"

#include <algorithm>
#include <memory>

namespace InventoryInjectorImproved::InventoryWalk
{
	namespace
	{
		using ExtraLists = RE::BSSimpleList<RE::ExtraDataList*>;

		constexpr std::uint32_t kLookupHeapContext = 0x62;

		RE::TESContainer* ContainerOf(RE::TESObjectREFR* a_owner)
		{
			using func_t = RE::TESContainer*(RE::TESObjectREFR*);
			static REL::Relocation<func_t> func{ REL::RelocationID(19276, 19702) };

			return a_owner ? func(a_owner) : nullptr;
		}

		std::int32_t ContainerCount(RE::TESContainer* a_container, RE::TESBoundObject* a_object)
		{
			using func_t = std::int32_t(RE::TESContainer*, RE::TESBoundObject*);
			static REL::Relocation<func_t> func{ REL::RelocationID(14383, 14529) };

			return func(a_container, a_object);
		}

		bool ContainerHas(RE::TESContainer* a_container, RE::TESBoundObject* a_object)
		{
			using func_t = bool(RE::TESContainer*, RE::TESBoundObject*);
			static REL::Relocation<func_t> func{ REL::RelocationID(14381, 14527) };

			return func(a_container, a_object);
		}

		std::int16_t ListCount(RE::ExtraDataList* a_list)
		{
			using func_t = std::int16_t(RE::ExtraDataList*);
			static REL::Relocation<func_t> func{ REL::RelocationID(11558, 11704) };

			return func(a_list);
		}

		bool ListLeveled(RE::ExtraDataList* a_list)
		{
			using func_t = bool(RE::ExtraDataList*);
			static REL::Relocation<func_t> func{ REL::RelocationID(11555, 11701) };

			return func(a_list);
		}

		RE::TESForm* EntryOwner(RE::InventoryEntryData* a_entry)
		{
			using func_t = RE::TESForm*(RE::InventoryEntryData*);
			static REL::Relocation<func_t> func{ REL::RelocationID(15755, 15993) };

			return func(a_entry);
		}

		void* Allocate(std::size_t a_size)
		{
			using func_t = void*(std::size_t);
			static REL::Relocation<func_t> func{ REL::RelocationID(10798, 10854) };

			return func(a_size);
		}

		RE::InventoryEntryData* ConstructWithListHead(void* a_memory, RE::TESBoundObject* a_object, std::int32_t a_count)
		{
			using func_t = RE::InventoryEntryData*(void*, RE::TESBoundObject*, std::int32_t);
			static REL::Relocation<func_t> func{ REL::RelocationID(15744, 15982) };

			return func(a_memory, a_object, a_count);
		}

		void PushFront(ExtraLists* a_lists, RE::ExtraDataList* a_list)
		{
			using func_t = void(ExtraLists*, RE::ExtraDataList**, void*, void*);
			static REL::Relocation<func_t> func{ REL::RelocationID(15945, 16199) };

			func(a_lists, &a_list, nullptr, nullptr);
		}

		void PushBack(ExtraLists* a_lists, RE::ExtraDataList* a_list)
		{
			using func_t = void(ExtraLists*, RE::ExtraDataList**, void*, void*);
			static REL::Relocation<func_t> func{ REL::RelocationID(15946, 16200) };

			func(a_lists, &a_list, nullptr, nullptr);
		}

		ExtraLists* EnsureListHead(RE::InventoryEntryData& a_entry)
		{
			if (a_entry.extraLists) {
				return a_entry.extraLists;
			}
			void* const memory = Allocate(sizeof(ExtraLists));
			if (!memory) {
				return nullptr;
			}
			a_entry.extraLists = std::construct_at(static_cast<ExtraLists*>(memory));

			return a_entry.extraLists;
		}

		RE::InventoryEntryData* NewEntry(const GameAnswer& a_answer)
		{
			void* const memory = Allocate(sizeof(RE::InventoryEntryData));
			if (!memory) {
				return nullptr;
			}
			if (a_answer.withListHead) {
				return ConstructWithListHead(memory, a_answer.object, a_answer.count);
			}

			return std::construct_at(static_cast<RE::InventoryEntryData*>(memory), a_answer.object, a_answer.count);
		}
	}

	GameInventory::GameInventory(RE::InventoryChanges& a_changes) :
		_changes(&a_changes),
		_container(ContainerOf(a_changes.owner))
	{
		if (!a_changes.entryList) {
			return;
		}
		for (auto* const entry : *a_changes.entryList) {
			if (entry) {
				_firstEntries.try_emplace(entry->object, entry);
			}
		}
	}

	std::vector<GameInventory::Object> GameInventory::UniqueBaseObjects() const
	{
		std::vector<Object> objects;
		if (!_container) {
			return objects;
		}
		RE::BSScrapArray<RE::ContainerObject*> unique;
		_container->CollectUniqueInventoryObjects(unique);
		objects.reserve(unique.size());
		for (const auto* const object : unique) {
			if (object) {
				objects.push_back(object->obj);
			}
		}

		return objects;
	}

	std::vector<GameInventory::Entry> GameInventory::Entries() const
	{
		std::vector<Entry> entries;
		if (!_changes->entryList) {
			return entries;
		}
		for (auto* const entry : *_changes->entryList) {
			if (!entry) {
				break;
			}
			entries.push_back(entry);
		}

		return entries;
	}

	bool GameInventory::IsLeveledList(Object a_object)
	{
		return a_object && a_object->Is(RE::FormType::LeveledItem);
	}

	bool GameInventory::HasBaseContainer() const
	{
		return _container != nullptr;
	}

	std::int32_t GameInventory::BaseCount(Object a_object) const
	{
		return _container ? ContainerCount(_container, a_object) : 0;
	}

	bool GameInventory::InBase(Object a_object) const
	{
		return _container && ContainerHas(_container, a_object);
	}

	GameInventory::Entry GameInventory::FirstEntry(Object a_object) const
	{
		const auto it = _firstEntries.find(a_object);

		return it == _firstEntries.end() ? nullptr : it->second;
	}

	GameInventory::Object GameInventory::ObjectOf(Entry a_entry)
	{
		return a_entry->object;
	}

	std::int32_t GameInventory::CountDelta(Entry a_entry)
	{
		return a_entry->countDelta;
	}

	std::vector<GameInventory::List> GameInventory::ListsOf(Entry a_entry)
	{
		std::vector<List> lists;
		if (!a_entry->extraLists) {
			return lists;
		}
		for (auto* const list : *a_entry->extraLists) {
			if (!list) {
				break;
			}
			lists.push_back(list);
		}

		return lists;
	}

	std::int32_t GameInventory::Normalize(Entry a_entry)
	{
		return a_entry->NormalizeAndCountNonStackableExtraLists();
	}

	bool GameInventory::IsStackable(List a_list)
	{
		return a_list->IsInventoryStackable(true);
	}

	std::int32_t GameInventory::CountOf(List a_list)
	{
		return ListCount(a_list);
	}

	bool GameInventory::IsLeveled(List a_list)
	{
		return ListLeveled(a_list);
	}

	bool GameInventory::CopiesAllLists(Entry a_entry) const
	{
		if (!a_entry->extraLists || (!a_entry->GetFavoriteExtraList() && EntryOwner(a_entry) == _changes->owner)) {
			return false;
		}

		return std::ranges::any_of(*a_entry->extraLists, [](const RE::ExtraDataList* a_list) { return a_list != nullptr; });
	}

	RE::InventoryEntryData* Build(const GameAnswer& a_answer)
	{
		auto* const entry = NewEntry(a_answer);
		if (!entry) {
			return nullptr;
		}
		switch (a_answer.lists) {
		case Lists::None:
			break;
		case Lists::One:
			PushFront(entry->extraLists, a_answer.list);
			break;
		case Lists::AllFront:
			if (auto* const head = EnsureListHead(*entry)) {
				for (auto* const list : GameInventory::ListsOf(a_answer.entry)) {
					PushFront(head, list);
				}
			}
			break;
		case Lists::StackableBack:
			for (auto* const list : GameInventory::ListsOf(a_answer.entry)) {
				if (!GameInventory::IsStackable(list)) {
					continue;
				}
				if (auto* const head = EnsureListHead(*entry)) {
					PushBack(head, list);
				}
			}
			break;
		}

		return entry;
	}

	HeapContextScope::HeapContextScope() :
		_tls(RE::GetStaticTLSData()),
		_saved(_tls->taskFlag)
	{
		_tls->taskFlag = kLookupHeapContext;
	}

	HeapContextScope::~HeapContextScope()
	{
		_tls->taskFlag = _saved;
	}
}
