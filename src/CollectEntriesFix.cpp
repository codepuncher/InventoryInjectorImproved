#include "PCH.h"

#include "CollectEntriesFix.h"

#include "CraftStepTally.h"
#include "EntryOrder.h"
#include "Features.h"

#include <bit>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>  // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl

namespace InventoryInjectorImproved::CollectEntriesFix
{
	namespace
	{
		using EntryArray = RE::BSTArray<RE::InventoryEntryData*>;
		using CollectFn = void(RE::InventoryChanges*, RE::TESBoundObject*, EntryArray*);
		using EntryPtr = std::unique_ptr<RE::InventoryEntryData>;

		REL::Relocation<CollectFn>& OriginalCollect()
		{
			static REL::Relocation<CollectFn> original;

			return original;
		}

		bool& InstalledFlag()
		{
			static bool flag = false;

			return flag;
		}

		bool& VerifyFlag()
		{
			static bool flag = false;

			return flag;
		}

		RE::TESContainer* BaseContainerOf(RE::TESObjectREFR* a_owner)
		{
			auto* const base = a_owner ? a_owner->GetBaseObject() : nullptr;
			if (!base) {
				return nullptr;
			}
			if (auto* const container = base->As<RE::TESObjectCONT>()) {
				return container;
			}
			if (auto* const npc = base->As<RE::TESNPC>()) {
				return npc;
			}

			return nullptr;
		}

		std::vector<RE::ExtraDataList*> ExtraListsOf(const RE::InventoryEntryData& a_entry)
		{
			std::vector<RE::ExtraDataList*> lists;
			if (!a_entry.extraLists) {
				return lists;
			}
			for (auto* const list : *a_entry.extraLists) {
				if (!list) {
					break;
				}
				lists.push_back(list);
			}

			return lists;
		}

		bool FirstListLeveled(const RE::InventoryEntryData& a_entry)
		{
			if (!a_entry.extraLists) {
				return false;
			}
			for (const auto* const list : *a_entry.extraLists) {
				return list && list->HasType(RE::ExtraDataType::kLeveledItem);
			}

			return false;
		}

		class InventoryIndex
		{
		public:
			explicit InventoryIndex(RE::InventoryChanges& a_changes)
			{
				if (auto* const container = BaseContainerOf(a_changes.owner)) {
					AddBase(*container);
				}
				if (a_changes.entryList) {
					AddChanges(*a_changes.entryList);
				}
			}

			[[nodiscard]] std::optional<EntryOrder::Position> PositionOf(const RE::TESBoundObject* a_object) const
			{
				const auto it = _facts.find(a_object);
				if (it == _facts.end()) {
					return std::nullopt;
				}

				return EntryOrder::PositionOf(it->second);
			}

			/**
			 * Above the lookup's highest index: each object lists at most one entry per extra list plus one.
			 */
			[[nodiscard]] std::int32_t End() const { return _end; }

			[[nodiscard]] bool HasRepeatedEntries() const { return _repeatedEntries; }

		private:
			void AddBase(const RE::TESContainer& a_container)
			{
				std::int32_t baseIndex = 0;
				for (const auto* const object : std::span{ a_container.containerObjects, a_container.numContainerObjects }) {
					if (!object) {
						continue;
					}
					auto [it, inserted] = _facts.try_emplace(object->obj);
					auto& facts = it->second;
					facts.baseCount += object->count;
					if (!inserted) {
						continue;
					}
					facts.inBase = true;
					facts.leveledList = object->obj && object->obj->Is(RE::FormType::LeveledItem);
					facts.baseIndex = baseIndex++;
					_end += 1;
				}
			}

			void AddChanges(RE::BSSimpleList<RE::InventoryEntryData*>& a_entries)
			{
				std::int32_t changesIndex = 0;
				for (const auto* const entry : a_entries) {
					if (!entry) {
						break;
					}
					auto&      facts = _facts[entry->object];
					const auto lists = static_cast<std::int32_t>(ExtraListsOf(*entry).size());
					_end += 2 * (1 + lists);
					if (facts.hasEntry) {
						_repeatedEntries = true;
						++changesIndex;
						continue;
					}
					facts.hasEntry = true;
					facts.countDelta = entry->countDelta;
					facts.firstListLeveled = FirstListLeveled(*entry);
					facts.changesIndex = changesIndex++;
				}
			}

			std::unordered_map<const RE::TESBoundObject*, EntryOrder::ObjectFacts> _facts;
			std::int32_t                                                           _end{ 0 };
			bool                                                                   _repeatedEntries{ false };
		};

		/**
		 * Must add the same entries as the game's collect. Returns false,
		 * having added nothing, when the lookup's order can't be trusted.
		 */
		bool CollectBySearch(RE::InventoryChanges& a_changes, RE::TESBoundObject* a_object, EntryArray& a_out)
		{
			const InventoryIndex index{ a_changes };
			if (index.HasRepeatedEntries()) {
				return false;
			}
			const auto target = index.PositionOf(a_object);
			if (!target) {
				return true;
			}
			const auto classify = [&](const RE::InventoryEntryData* a_entry) {
				if (!a_entry) {
					return EntryOrder::Probe::NotBefore;
				}
				const auto position = index.PositionOf(a_entry->object);
				if (!position) {
					return EntryOrder::Probe::Unknown;
				}

				return *position < *target ? EntryOrder::Probe::Before : EntryOrder::Probe::NotBefore;
			};
			const auto start = EntryOrder::LowerBound(index.End(), [&](std::int32_t a_index) {
				const EntryPtr entry{ a_changes.GetInventoryItemAt(a_index) };

				return classify(entry.get());
			});
			if (!start) {
				return false;
			}
			EntryPtr first{ a_changes.GetInventoryItemAt(*start) };
			if (classify(first.get()) != EntryOrder::Probe::NotBefore) {
				return false;
			}
			for (auto i = *start + 1; first && first->object == a_object; ++i) {
				a_out.push_back(first.release());
				first.reset(a_changes.GetInventoryItemAt(i));
			}

			return true;
		}

		void Verify(RE::InventoryChanges* a_changes, RE::TESBoundObject* a_object, const EntryArray& a_out, std::uint32_t a_first)
		{
			EntryArray vanilla;
			OriginalCollect()(a_changes, a_object, &vanilla);
			std::vector<EntryPtr> owned;
			for (auto* const entry : vanilla) {
				owned.emplace_back(entry);
			}
			const auto    ours = a_out.size() - a_first;
			std::uint32_t mismatches = ours == vanilla.size() ? 0 : 1;
			for (std::uint32_t i = 0; mismatches == 0 && i < ours; ++i) {
				const auto& mine = *a_out[a_first + i];
				const auto& theirs = *vanilla[i];
				if (mine.object != theirs.object || mine.countDelta != theirs.countDelta || ExtraListsOf(mine) != ExtraListsOf(theirs)) {
					mismatches += 1;
				}
			}
			const auto formID = a_object->GetFormID();
			if (mismatches > 0) {
				logger::warn("CollectEntriesFix verify: {:08X} mismatch, {} entries against vanilla {}", formID, ours, vanilla.size());

				return;
			}
			logger::info("CollectEntriesFix verify: {:08X} OK ({} entries)", formID, ours);
		}

		void Collect(RE::InventoryChanges* a_changes, RE::TESBoundObject* a_object, EntryArray* a_out)
		{
			if (!a_changes || !a_object || !a_out || !Features::IsEnabled()) {
				OriginalCollect()(a_changes, a_object, a_out);

				return;
			}
			const auto first = a_out->size();
			if (!CollectBySearch(*a_changes, a_object, *a_out)) {
				logger::debug("CollectEntriesFix: {:08X} not placed, used the game's collect", a_object->GetFormID());
				OriginalCollect()(a_changes, a_object, a_out);

				return;
			}
			if (VerifyFlag()) {
				Verify(a_changes, a_object, *a_out, first);
			}
		}
	}

	void Install()
	{
		if (InstalledFlag() || REL::Module::IsVR()) {
			return;
		}
		const REL::Relocation<std::uintptr_t>  site{ REL::RelocationID(50228, 51157), REL::Relocate(0x71, 0x72) };
		const auto                             address = site.address();
		const std::span<const std::uint8_t, 5> bytes{ std::bit_cast<const std::uint8_t*>(address), 5 };
		const auto                             target = DecodeCallTarget(bytes, address);
		if (!target || *target != REL::Relocation<std::uintptr_t>{ REL::RelocationID(15867, 16107) }.address()) {
			logger::warn("CollectEntriesFix: container item lookup is not the expected call, container transfers are not sped up");

			return;
		}
		auto& trampoline = SKSE::GetTrampoline();
		OriginalCollect() = trampoline.write_call<5>(address, Collect);
		InstalledFlag() = true;
		logger::info("CollectEntriesFix: installed, trampoline {} of {} bytes used", trampoline.allocated_size(), trampoline.capacity());
	}

	bool IsInstalled()
	{
		return InstalledFlag();
	}

	void SetVerify(bool a_on)
	{
		VerifyFlag() = a_on;
	}
}
