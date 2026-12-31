#pragma once

#include <cstddef>

namespace InventoryInjectorImproved
{
	inline constexpr std::size_t kCallVeneerSize = 14;  // sizeof(TrampolineAssembly) in CommonLibSSE-NG SKSE::Trampoline::write_5branch

	inline constexpr std::size_t kBarterListPassVeneers = 3;
	inline constexpr std::size_t kCollectEntriesFixVeneers = 2;
	inline constexpr std::size_t kConsoleHookVeneers = 1;
	inline constexpr std::size_t kContainerListPassVeneers = 5;
	inline constexpr std::size_t kCraftingListPassVeneers = 1;
	inline constexpr std::size_t kInventoryListPassVeneers = 3;
	inline constexpr std::size_t kListFillFixVeneers = 6;

#ifdef I5_FRAME_PROBE
	inline constexpr std::size_t kFrameProbeVeneers = 2;
	inline constexpr std::size_t kCraftConfirmProbeVeneers = 32;
	inline constexpr std::size_t kContainerRebuildProbeVeneers = 39;
#else
	inline constexpr std::size_t kFrameProbeVeneers = 0;
	inline constexpr std::size_t kCraftConfirmProbeVeneers = 0;
	inline constexpr std::size_t kContainerRebuildProbeVeneers = 0;
#endif

	inline constexpr std::size_t kTrampolineSize = (kBarterListPassVeneers + kCollectEntriesFixVeneers + kConsoleHookVeneers + kContainerListPassVeneers + kCraftingListPassVeneers + kInventoryListPassVeneers + kListFillFixVeneers + kFrameProbeVeneers + kCraftConfirmProbeVeneers +
													   kContainerRebuildProbeVeneers) *
	                                               kCallVeneerSize;
}
