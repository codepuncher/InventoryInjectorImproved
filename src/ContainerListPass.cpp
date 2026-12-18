#include "PCH.h"

#include "ContainerListPass.h"

#include "CraftStepTally.h"
#include "GameCode.h"
#include "WornConditionHook.h"  // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>  // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl
#include <optional>
#include <span>

namespace InventoryInjectorImproved::ContainerListPass
{
	namespace
	{
		using RebuildFn = void(RE::ContainerMenu*);

		struct SiteOffset
		{
			std::ptrdiff_t se;
			std::ptrdiff_t ae;
		};

		constexpr std::array kSiteOffsets{
			SiteOffset{ .se = 0x1AB, .ae = 0x1E5 },
			SiteOffset{ .se = 0x1D7, .ae = 0x21D },
			SiteOffset{ .se = 0x203, .ae = 0x255 },
			SiteOffset{ .se = 0x3CD, .ae = 0x50E },
			SiteOffset{ .se = 0x9EC, .ae = 0xE1A },
		};

		constexpr std::array<std::uint8_t, 3> kLoadMenuIntoRcxAE{ 0x48, 0x8B, 0xCF };
		constexpr std::array<std::uint8_t, 3> kLoadMenuIntoRcxSE{ 0x48, 0x8B, 0xCE };

		std::size_t& HookedSites()
		{
			static std::size_t count = 0;

			return count;
		}

		template <std::size_t Site>
		struct RebuildHook
		{
			static inline REL::Relocation<RebuildFn> original;

			static void Thunk(RE::ContainerMenu* a_menu)
			{
				const WornConditionHook::PassScope scope;
				original(a_menu);
			}
		};

		template <std::size_t Site>
		void HookSite(std::uintptr_t a_rebuild)
		{
			const auto [se, ae] = kSiteOffsets[Site];
			const REL::Relocation<std::uintptr_t> site{ REL::RelocationID(50197, 51126), REL::Relocate(se, ae) };
			const auto&                           loadMenu = REL::Module::IsAE() ? kLoadMenuIntoRcxAE : kLoadMenuIntoRcxSE;
			const auto                            address = site.address();
			if (!InGameCode(address - loadMenu.size()) || !InGameCode(address + 4)) {
				logger::warn("ContainerListPass: container list call {} is outside the game's code", Site + 1);

				return;
			}
			const std::span<const std::uint8_t, 8> bytes{ std::bit_cast<const std::uint8_t*>(address - loadMenu.size()), 8 };
			const auto                             loadsMenu = std::ranges::equal(bytes.first<3>(), loadMenu);
			const auto                             target = DecodeCallTarget(bytes.last<5>(), address);
			if (!loadsMenu || !target || (*target != a_rebuild && InGameCode(*target))) {
				logger::warn("ContainerListPass: container list call {} is not the expected call", Site + 1);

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

		const REL::Relocation<std::uintptr_t> rebuild{ REL::RelocationID(50215, 51144) };
		const auto                            address = rebuild.address();
		HookSite<0>(address);
		HookSite<1>(address);
		HookSite<2>(address);
		HookSite<3>(address);
		HookSite<4>(address);
		const auto& trampoline = SKSE::GetTrampoline();
		logger::info("ContainerListPass: installed at {} of {} calls, trampoline {} of {} bytes used", HookedSites(), kSiteOffsets.size(),
			trampoline.allocated_size(), trampoline.capacity());
	}

	bool IsInstalled()
	{
		return HookedSites() > 0;
	}
}
