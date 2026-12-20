#include "PCH.h"

#include "CollectEntriesFix.h"

#include "CraftStepTally.h"
#include "Features.h"
#include "GameInventory.h"

#include <bit>
#include <cstdint>
#include <memory>
#include <span>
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

		void CollectByWalk(RE::InventoryChanges& a_changes, RE::TESBoundObject* a_object, EntryArray& a_out)
		{
			const InventoryWalk::HeapContextScope heapContext;
			InventoryWalk::GameInventory          inventory{ a_changes };
			if (!inventory.FirstEntry(a_object) && !inventory.InBase(a_object)) {
				return;
			}
			InventoryWalk::GameWalk walk{ inventory };
			bool                    matched = false;
			while (const auto answer = walk.Next()) {
				if (answer->object != a_object) {
					if (matched) {
						return;
					}
					continue;
				}
				matched = true;
				if (auto* const entry = InventoryWalk::Build(*answer)) {
					a_out.push_back(entry);
				}
			}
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
			CollectByWalk(*a_changes, a_object, *a_out);
			if (VerifyFlag()) {
				Verify(a_changes, a_object, *a_out, first);
			}
		}

		bool InstallAt(REL::RelocationID a_function, std::size_t a_offset, std::string_view a_sped)
		{
			const REL::Relocation<std::uintptr_t>  site{ a_function, static_cast<std::ptrdiff_t>(a_offset) };
			const auto                             address = site.address();
			const std::span<const std::uint8_t, 5> bytes{ std::bit_cast<const std::uint8_t*>(address), 5 };
			const auto                             target = DecodeCallTarget(bytes, address);
			if (!target || *target != REL::Relocation<std::uintptr_t>{ REL::RelocationID(15867, 16107) }.address()) {
				logger::warn("CollectEntriesFix: item lookup for {} is not the expected call, {} are not sped up", a_sped, a_sped);

				return false;
			}
			OriginalCollect() = SKSE::GetTrampoline().write_call<5>(address, Collect);

			return true;
		}
	}

	void Install()
	{
		if (InstalledFlag() || REL::Module::IsVR()) {
			return;
		}
		const bool containers = InstallAt(REL::RelocationID(50228, 51157), REL::Relocate(0x71, 0x72), "container transfers");
		const bool sales = InstallAt(REL::RelocationID(50019, 50960), REL::Relocate(0x71, 0x18E), "vendor sales");
		if (!containers && !sales) {
			return;
		}
		InstalledFlag() = true;
		const auto& trampoline = SKSE::GetTrampoline();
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
