#include "PCH.h"

#include "BarterChestUpdate.h"

#include "BarterRowDiff.h"
#include "Features.h"

#include <cstddef>
#include <ranges>
#include <utility>  // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl
#include <vector>   // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl

namespace InventoryInjectorImproved::BarterChestUpdate
{
	namespace
	{
		using ProcessMessageFn = RE::UI_MESSAGE_RESULTS(RE::BarterMenu*, RE::UIMessage&);

		constexpr std::size_t kLoggedRowLimit = 10;

		struct Flags
		{
			bool installed = false;
			bool verify = false;
			bool relabeled = false;
		};

		Flags& GetFlags()
		{
			static Flags flags;

			return flags;
		}

		REL::Relocation<ProcessMessageFn>& OriginalProcessMessage()
		{
			static REL::Relocation<ProcessMessageFn> original;

			return original;
		}

		RE::RefHandle MerchantChestHandle()
		{
			const auto        vendor = RE::TESObjectREFR::LookupByHandle(RE::BarterMenu::GetTargetRefHandle());
			auto* const       actor = vendor ? vendor->As<RE::Actor>() : nullptr;
			const auto* const faction = actor ? actor->GetActorRuntimeData().vendorFaction : nullptr;
			auto* const       chest = faction ? faction->vendorData.merchantContainer : nullptr;

			return chest ? chest->GetHandle().native_handle() : 0;
		}

		RE::UI_MESSAGE_RESULTS ProcessMessage(RE::BarterMenu* a_menu, RE::UIMessage& a_message)
		{
			auto* const update = a_message.type == RE::UI_MESSAGE_TYPE::kInventoryUpdate ? skyrim_cast<RE::InventoryUpdateData*>(a_message.data) : nullptr;
			if (!update || !update->updateObj || !Features::IsEnabled()) {
				return OriginalProcessMessage()(a_menu, a_message);
			}
			const auto chest = MerchantChestHandle();
			if (!chest || update->inventoryRef != chest) {
				return OriginalProcessMessage()(a_menu, a_message);
			}
			update->inventoryRef = RE::BarterMenu::GetTargetRefHandle();
			GetFlags().relabeled = true;
			const auto result = OriginalProcessMessage()(a_menu, a_message);
			update->inventoryRef = chest;

			return result;
		}

		std::vector<BarterRowDiff::Row> Rows(RE::BarterMenu* a_menu)
		{
			std::vector<BarterRowDiff::Row> rows;
			auto* const                     list = a_menu->GetRuntimeData().itemList;
			if (!list) {
				return rows;
			}
			rows.reserve(list->items.size());
			for (auto* const item : list->items) {
				if (!item) {
					continue;
				}
				auto&       data = item->data;
				const auto* object = data.objDesc ? data.objDesc->object : nullptr;
				const char* name = data.GetName();
				rows.push_back({
					.formID = object ? object->GetFormID() : 0,
					.count = data.GetCount(),
					.filterFlag = data.GetFilterFlag(),
					.name = name ? name : "",
				});
			}

			return rows;
		}

		void LogRows(const char* a_label, const std::vector<BarterRowDiff::Row>& a_rows)
		{
			for (const auto& row : a_rows | std::views::take(kLoggedRowLimit)) {
				logger::warn("BarterChestUpdate verify: {} {:08X} x{} filter {:X} {}", a_label, row.formID, row.count, row.filterFlag, row.name);
			}
		}

		void VerifiedRebuild(RE::BarterMenu* a_menu, RebuildFn* a_rebuild)
		{
			a_rebuild(a_menu);
			auto updated = Rows(a_menu);
			a_rebuild(a_menu);
			auto       rebuilt = Rows(a_menu);
			const auto rowCount = rebuilt.size();
			const auto diff = BarterRowDiff::Compare(std::move(updated), std::move(rebuilt));
			logger::info("BarterChestUpdate verify: {} rows, {} missing, {} extra against a full rebuild", rowCount, diff.missing.size(), diff.extra.size());
			LogRows("missing", diff.missing);
			LogRows("extra", diff.extra);
		}
	}

	void Install()
	{
		if (GetFlags().installed || REL::Module::IsVR()) {
			return;
		}
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_BarterMenu[0] };
		if (!vtbl.address()) {
			return;
		}
		OriginalProcessMessage() = vtbl.write_vfunc(0x4, ProcessMessage);
		GetFlags().installed = true;
		logger::info("BarterChestUpdate: installed");
	}

	bool IsInstalled()
	{
		return GetFlags().installed;
	}

	void SetVerify(bool a_on)
	{
		GetFlags().verify = a_on;
	}

	void Rebuild(RE::BarterMenu* a_menu, RebuildFn* a_rebuild)
	{
		const auto relabeled = std::exchange(GetFlags().relabeled, false);
		if (!relabeled || !GetFlags().verify || !a_menu || a_menu->GetRuntimeData().unk80.empty()) {
			a_rebuild(a_menu);

			return;
		}
		VerifiedRebuild(a_menu, a_rebuild);
	}
}
