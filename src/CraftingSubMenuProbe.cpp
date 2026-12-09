#include "PCH.h"

#include "CraftingSubMenuProbe.h"

#include "CraftConfirmProbe.h"
#include "FrameProbe.h"
#include "FrameSpike.h"  // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl

#include <chrono>
#include <type_traits>
#include <utility>

namespace InventoryInjectorImproved::CraftingSubMenuProbe
{
	namespace
	{
		using SubMenu = RE::CraftingSubMenus::CraftingSubMenu;

		constexpr double kSlowCallMs = 5.0;

		template <class F>
		void Time(ListStep a_step, const char* a_name, F&& a_fn)
		{
			if (!spdlog::should_log(spdlog::level::debug)) {
				std::forward<F>(a_fn)();

				return;
			}
			const auto t0 = std::chrono::steady_clock::now();
			std::forward<F>(a_fn)();
			const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count();
			FrameProbe::NoteListStep(a_step, ns);
			const double ms = static_cast<double>(ns) / 1'000'000.0;
			if (ms >= kSlowCallMs) {
				logger::debug("CraftingSubMenuProbe: {} {:.1f} ms on {} thread", a_name, ms, FrameProbe::OnMainThread() ? "main" : "worker");
			}
		}

		template <class Menu>
		struct SubMenuHooks
		{
			using ListFn = void(SubMenu*);
			using UserEventFn = bool(SubMenu*, RE::BSFixedString*);
			using ItemCardFn = void(SubMenu*, RE::ItemCard*);

			static inline REL::Relocation<ListFn>      originalSmithingList;
			static inline REL::Relocation<UserEventFn> originalUserEvent;
			static inline REL::Relocation<ListFn>      originalConstructibleList;
			static inline REL::Relocation<ItemCardFn>  originalItemCard;

			static void UpdateSmithingList(SubMenu* a_this)
			{
				Time(ListStep::SubList, "UpdateSmithingList", [&] { originalSmithingList(a_this); });
			}

			static bool ProcessUserEvent(SubMenu* a_this, RE::BSFixedString* a_control)
			{
				bool handled = false;
				Time(ListStep::SubUserEvent, "ProcessUserEvent", [&] { handled = originalUserEvent(a_this, a_control); });

				return handled;
			}

			static void UpdateConstructibleList(SubMenu* a_this)
			{
				Time(ListStep::SubList, "UpdateConstructibleList", [&] { originalConstructibleList(a_this); });
			}

			static void SetItemCardInfo(SubMenu* a_this, RE::ItemCard* a_itemCard)
			{
				Time(ListStep::SubItemCard, "SetItemCardInfo", [&] { originalItemCard(a_this, a_itemCard); });
			}

			static std::size_t Install()
			{
				REL::Relocation<std::uintptr_t> vtbl{ Menu::VTABLE[0] };
				if (!vtbl.address()) {
					return 0;
				}
				originalSmithingList = vtbl.write_vfunc(0x2, UpdateSmithingList);
				originalUserEvent = vtbl.write_vfunc(0x5, ProcessUserEvent);
				originalConstructibleList = vtbl.write_vfunc(0x6, UpdateConstructibleList);
				originalItemCard = vtbl.write_vfunc(0x7, SetItemCardInfo);

				return 4;
			}
		};

		template <class Callback>
		struct ConfirmHooks
		{
			using RunFn = void(RE::IMessageBoxCallback*, std::uint8_t);

			static inline REL::Relocation<RunFn> originalRun;

			static void Run(RE::IMessageBoxCallback* a_this, std::uint8_t a_button)
			{
				if constexpr (std::is_same_v<Callback, RE::CraftingSubMenus::ConstructibleObjectMenu::CreationConfirmCallback>) {
					CraftConfirmProbe::BeginCraft();
					const auto t0 = std::chrono::steady_clock::now();
					Time(ListStep::CraftConfirm, "craft confirm", [&] { originalRun(a_this, a_button); });
					CraftConfirmProbe::EndCraft(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());

					return;
				}
				Time(ListStep::CraftConfirm, "craft confirm", [&] { originalRun(a_this, a_button); });
			}

			static std::size_t Install()
			{
				REL::Relocation<std::uintptr_t> vtbl{ Callback::VTABLE[0] };
				if (!vtbl.address()) {
					return 0;
				}
				originalRun = vtbl.write_vfunc(0x1, Run);

				return 1;
			}
		};
	}

	void Install()
	{
		namespace CS = RE::CraftingSubMenus;

		const std::size_t hooked = SubMenuHooks<CS::SmithingMenu>::Install() +
		                           SubMenuHooks<CS::ConstructibleObjectMenu>::Install() +
		                           SubMenuHooks<CS::CraftingSubMenus::AlchemyMenu>::Install() +
		                           SubMenuHooks<CS::EnchantConstructMenu>::Install() +
		                           ConfirmHooks<CS::SmithingMenu::SmithingConfirmCallback>::Install() +
		                           ConfirmHooks<CS::ConstructibleObjectMenu::CreationConfirmCallback>::Install() +
		                           ConfirmHooks<CS::CraftingSubMenus::AlchemyMenu::CraftItemCallback>::Install() +
		                           ConfirmHooks<CS::EnchantConstructMenu::EnchantMenuCraftCallback>::Install();
		logger::info("CraftingSubMenuProbe: hooked {} vfuncs", hooked);
	}
}
