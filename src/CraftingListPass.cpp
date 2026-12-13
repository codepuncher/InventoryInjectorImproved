#include "PCH.h"

#include "CraftingListPass.h"

#include "CraftStepTally.h"
#include "WornConditionHook.h"

#include <bit>
#include <cstdint>
#include <optional>
#include <span>

namespace InventoryInjectorImproved::CraftingListPass
{
	namespace
	{
		using Menu = RE::CraftingSubMenus::ConstructibleObjectMenu;
		using PopulateFn = void(Menu*, RE::BSTArray<Menu::ItemEntry>&);

		REL::Relocation<PopulateFn>& OriginalPopulate()
		{
			static REL::Relocation<PopulateFn> original;

			return original;
		}

		void Populate(Menu* a_menu, RE::BSTArray<Menu::ItemEntry>& a_entries)
		{
			const WornConditionHook::PassScope scope;
			OriginalPopulate()(a_menu, a_entries);
		}

		bool InGameCode(std::uintptr_t a_address)
		{
			const auto text = REL::Module::get().segment(REL::Segment::textx);

			return a_address >= text.address() && a_address < text.address() + text.size();
		}
	}

	void Install()
	{
		static bool installed = false;
		if (installed) {
			return;
		}
		installed = true;

		const REL::Relocation<std::uintptr_t>  site{ REL::VariantID(50510, 51401, 0x89B630), REL::VariantOffset(0x22D, 0x2C8, 0x22D) };
		const auto                             address = site.address();
		const std::span<const std::uint8_t, 5> bytes{ std::bit_cast<const std::uint8_t*>(address), 5 };
		const auto                             target = DecodeCallTarget(bytes, address);
		if (!target) {
			logger::warn("CraftingListPass: recipe list fill is not a call on this runtime, forge crafting is not sped up");

			return;
		}
		const bool chained = !InGameCode(*target);
		if (!REL::Module::IsVR() && !chained && *target != REL::Relocation<std::uintptr_t>{ REL::RelocationID(50313, 51227) }.address()) {
			logger::warn("CraftingListPass: recipe list fill calls an unexpected function, forge crafting is not sped up");

			return;
		}
		auto& trampoline = SKSE::GetTrampoline();
		OriginalPopulate() = trampoline.write_call<5>(address, Populate);
		logger::info("CraftingListPass: installed{}, trampoline {} of {} bytes used", chained ? " (chained onto another plugin)" : "",
			trampoline.allocated_size(), trampoline.capacity());
	}
}
