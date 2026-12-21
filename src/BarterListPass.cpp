#include "PCH.h"

#include "BarterListPass.h"

#include "BarterChestUpdate.h"
#include "CraftStepTally.h"
#include "GameCode.h"
#include "WornConditionHook.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>  // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl
#include <optional>
#include <span>

namespace InventoryInjectorImproved::BarterListPass
{
	namespace
	{
		using RebuildFn = void(RE::BarterMenu*);

		struct SiteOffset
		{
			std::ptrdiff_t se;
			std::ptrdiff_t ae;
		};

		constexpr std::array kSiteOffsets{
			SiteOffset{ .se = 0x163, .ae = 0x187 },
			SiteOffset{ .se = 0x1E1, .ae = 0x2F1 },
			SiteOffset{ .se = 0x72F, .ae = 0x9E9 },
		};

		constexpr std::array<std::uint8_t, 3> kLoadMenuIntoRcxAE{ 0x48, 0x8B, 0xCE };
		constexpr std::array<std::uint8_t, 3> kLoadMenuIntoRcxSE{ 0x48, 0x8B, 0xCF };

		std::size_t& HookedSites()
		{
			static std::size_t count = 0;

			return count;
		}

		template <std::size_t Site>
		struct RebuildHook
		{
			static inline REL::Relocation<RebuildFn> original;

			static void CallOriginal(RE::BarterMenu* a_menu)
			{
				original(a_menu);
			}

			static void Thunk(RE::BarterMenu* a_menu)
			{
				const WornConditionHook::PassScope scope;
				BarterChestUpdate::Rebuild(a_menu, CallOriginal);
			}
		};

		template <std::size_t Site>
		void HookSite(std::uintptr_t a_rebuild)
		{
			const auto [se, ae] = kSiteOffsets[Site];
			const REL::Relocation<std::uintptr_t> site{ REL::RelocationID(50001, 50945), REL::Relocate(se, ae) };
			const auto&                           loadMenu = REL::Module::IsAE() ? kLoadMenuIntoRcxAE : kLoadMenuIntoRcxSE;
			const auto                            address = site.address();
			if (!InGameCode(address - loadMenu.size()) || !InGameCode(address + 4)) {
				logger::warn("BarterListPass: vendor list call {} is outside the game's code", Site + 1);

				return;
			}
			const std::span<const std::uint8_t, 8> bytes{ std::bit_cast<const std::uint8_t*>(address - loadMenu.size()), 8 };
			const auto                             loadsMenu = std::ranges::equal(bytes.first<3>(), loadMenu);
			const auto                             target = DecodeCallTarget(bytes.last<5>(), address);
			if (!loadsMenu || !target || (*target != a_rebuild && InGameCode(*target))) {
				logger::warn("BarterListPass: vendor list call {} is not the expected call", Site + 1);

				return;
			}
			RebuildHook<Site>::original = SKSE::GetTrampoline().write_call<5>(address, RebuildHook<Site>::Thunk);
			++HookedSites();
		}
	}

	void Install()
	{
		static bool attempted = false;
		if (attempted || REL::Module::IsVR()) {
			return;
		}
		attempted = true;

		const REL::Relocation<std::uintptr_t> rebuild{ REL::RelocationID(50014, 50958) };
		const auto                            address = rebuild.address();
		HookSite<0>(address);
		HookSite<1>(address);
		HookSite<2>(address);
		const auto& trampoline = SKSE::GetTrampoline();
		logger::info("BarterListPass: installed at {} of {} calls, trampoline {} of {} bytes used", HookedSites(), kSiteOffsets.size(),
			trampoline.allocated_size(), trampoline.capacity());
	}

	bool IsInstalled()
	{
		return HookedSites() > 0;
	}
}
