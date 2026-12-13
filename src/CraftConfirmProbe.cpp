#include "PCH.h"

#include "CraftConfirmProbe.h"

#include "CraftStepTally.h"
#include "FrameProbe.h"

#include <array>
#include <chrono>
#include <ranges>  // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl
#include <span>
#include <string_view>
#include <type_traits>  // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl
#include <vector>       // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl

namespace InventoryInjectorImproved::CraftConfirmProbe
{
	namespace
	{
		struct State
		{
			bool           craftOpen{ false };
			CraftStepTally tally;
		};

		State& Get()
		{
			static State state;

			return state;
		}

		bool ShouldTime()
		{
			return Get().craftOpen && spdlog::should_log(spdlog::level::debug) && FrameProbe::OnMainThread();
		}

		std::int64_t ElapsedNs(std::chrono::steady_clock::time_point a_start)
		{
			return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - a_start).count();
		}

		template <CraftStep S, class F, int Site = 0>
		struct StepHook;

		template <CraftStep S, class R, class... Args, int Site>
		struct StepHook<S, R(Args...), Site>
		{
			static inline REL::Relocation<R(Args...)> original;

			static R Thunk(Args... a_args)
			{
				if (!ShouldTime()) {
					return original(a_args...);
				}
				const auto t0 = std::chrono::steady_clock::now();
				if constexpr (std::is_void_v<R>) {
					original(a_args...);
					Get().tally.Add(S, ElapsedNs(t0));
				} else {
					R result = original(a_args...);
					Get().tally.Add(S, ElapsedNs(t0));

					return result;
				}
			}

			static void Write(std::uintptr_t a_site)
			{
				original = SKSE::GetTrampoline().write_call<5>(a_site, Thunk);
			}
		};

		using ConsumeHook = StepHook<CraftStep::Consume, bool(RE::BGSConstructibleObject*)>;
		using NotifyHook = StepHook<CraftStep::Notify, void(RE::TESForm*, std::uint32_t, bool, bool, const char*)>;
		using XpHook = StepHook<CraftStep::Xp, float(RE::BGSConstructibleObject*)>;
		using StoryHook = StepHook<CraftStep::Story, std::uint32_t(RE::BGSStoryEventManager*, std::uint32_t, const void*)>;
		using CraftedHook = StepHook<CraftStep::Crafted, void(void*, const RE::ItemCrafted::Event*)>;
		using RebuildHook = StepHook<CraftStep::Rebuild, void(RE::CraftingSubMenus::ConstructibleObjectMenu*)>;
		using SoundHook = StepHook<CraftStep::Sound, void(const char*)>;
		using ConditionHook = StepHook<CraftStep::Condition, bool(RE::BGSConstructibleObject*, RE::TESForm*, bool)>;
		using InvalidateHook = StepHook<CraftStep::Invalidate,
			bool(void*, void*, RE::GFxValue*, const char*, const RE::GFxValue*, RE::UPInt, bool)>;
		using ClearHook = StepHook<CraftStep::Clear, void(void*)>;
		using AppendSeHook = StepHook<CraftStep::Append, void(void*, RE::BGSConstructibleObject*)>;
		using AppendAeHook = StepHook<CraftStep::Append, std::uint32_t(void*, void*, std::uint32_t, std::uint32_t)>;
		using SortHook = StepHook<CraftStep::Sort, void(void*, void*, std::uint32_t, std::uint32_t)>;
		using SortHighHook = StepHook<CraftStep::Sort, void(void*, void*, std::uint32_t, std::uint32_t), 1>;
		using SortPartitionHook = StepHook<CraftStep::Sort, std::uint32_t(void*, void*, std::uint32_t, std::uint32_t)>;
		using KeywordFormHook = StepHook<CraftStep::KeywordForm, void*(RE::TESForm*)>;
		using MapCopyAeHook = StepHook<CraftStep::MapCopy, void(void*, const void*)>;
		using MapReserveSeHook = StepHook<CraftStep::MapCopy, void(void*, std::uint32_t)>;
		using MapCopySeHook = StepHook<CraftStep::MapCopy, void(void*, void*)>;
		using MapLookupAeHook = StepHook<CraftStep::MapLookup, void(void*, std::uint32_t)>;
		using MapLookupLastAeHook = StepHook<CraftStep::MapLookup, void(void*, std::uint32_t), 1>;
		using MapLookupSeHook = StepHook<CraftStep::MapLookup, void(void*, void*)>;
		using MapDestroyHook = StepHook<CraftStep::MapDestroy, void(void*)>;
		using PopulateHook = StepHook<CraftStep::Populate, void(RE::CraftingSubMenus::ConstructibleObjectMenu*, void*)>;
		using GetMemberHook = StepHook<CraftStep::GetMember, bool(void*, void*, const char*, RE::GFxValue*, bool)>;
		using FinishListHook = StepHook<CraftStep::Finish, void(RE::CraftingSubMenus::ConstructibleObjectMenu*, void*, std::uint32_t)>;
		using FinishMenuHook = StepHook<CraftStep::Finish, void(RE::CraftingSubMenus::ConstructibleObjectMenu*)>;
		using FinishReleaseHook = StepHook<CraftStep::Finish, void(void*, RE::GFxValue*, void*)>;

		struct Site
		{
			std::string_view name;
			std::uint64_t    seFunction;
			std::uint64_t    aeFunction;
			std::ptrdiff_t   seOffset;
			std::ptrdiff_t   aeOffset;
			std::uint64_t    seTarget;
			std::uint64_t    aeTarget;
			void (*write)(std::uintptr_t);
			bool chainable{ false };
		};

		constexpr std::uint64_t kSeCraft = 50476;
		constexpr std::uint64_t kAeCraft = 51369;
		constexpr std::uint64_t kSeRebuild = 50510;
		constexpr std::uint64_t kAeRebuild = 51401;

		constexpr std::array kSites{
			Site{ .name = "consume", .seFunction = kSeCraft, .aeFunction = kAeCraft, .seOffset = 0x3A, .aeOffset = 0x43, .seTarget = 16562, .aeTarget = 16917, .write = ConsumeHook::Write },
			Site{ .name = "notify", .seFunction = kSeCraft, .aeFunction = kAeCraft, .seOffset = 0x5D, .aeOffset = 0x68, .seTarget = 50741, .aeTarget = 51636, .write = NotifyHook::Write },
			Site{ .name = "xp", .seFunction = kSeCraft, .aeFunction = kAeCraft, .seOffset = 0x65, .aeOffset = 0x70, .seTarget = 25917, .aeTarget = 26500, .write = XpHook::Write },
			Site{ .name = "story", .seFunction = kSeCraft, .aeFunction = kAeCraft, .seOffset = 0x136, .aeOffset = 0x23F, .seTarget = 31576, .aeTarget = 32359, .write = StoryHook::Write },
			Site{ .name = "crafted", .seFunction = kSeCraft, .aeFunction = kAeCraft, .seOffset = 0x15D, .aeOffset = 0x266, .seTarget = 50506, .aeTarget = 51397, .write = CraftedHook::Write },
			Site{ .name = "rebuild", .seFunction = kSeCraft, .aeFunction = kAeCraft, .seOffset = 0x165, .aeOffset = 0x26E, .seTarget = kSeRebuild, .aeTarget = kAeRebuild, .write = RebuildHook::Write },
			Site{ .name = "sound", .seFunction = kSeCraft, .aeFunction = kAeCraft, .seOffset = 0x191, .aeOffset = 0x29C, .seTarget = 52054, .aeTarget = 52939, .write = SoundHook::Write },
			Site{ .name = "cond", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x9D, .aeOffset = 0xBC, .seTarget = 16560, .aeTarget = 16915, .write = ConditionHook::Write },
			Site{ .name = "invld", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x298, .aeOffset = 0x342, .seTarget = 80233, .aeTarget = 82256, .write = InvalidateHook::Write },
			Site{ .name = "clear", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x3D, .aeOffset = 0x3F, .seTarget = 66915, .aeTarget = 68170, .write = ClearHook::Write },
			Site{ .name = "append", .seFunction = kSeRebuild, .aeFunction = 0, .seOffset = 0xAC, .aeOffset = 0, .seTarget = 50281, .aeTarget = 0, .write = AppendSeHook::Write },
			Site{ .name = "append", .seFunction = 0, .aeFunction = kAeRebuild, .seOffset = 0, .aeOffset = 0xDF, .seTarget = 0, .aeTarget = 68163, .write = AppendAeHook::Write },
			Site{ .name = "sort", .seFunction = 0, .aeFunction = kAeRebuild, .seOffset = 0, .aeOffset = 0x128, .seTarget = 0, .aeTarget = 51217, .write = SortHook::Write },
			Site{ .name = "sort partition", .seFunction = kSeRebuild, .aeFunction = 0, .seOffset = 0xE8, .aeOffset = 0, .seTarget = 50291, .aeTarget = 0, .write = SortPartitionHook::Write },
			Site{ .name = "sort low", .seFunction = kSeRebuild, .aeFunction = 0, .seOffset = 0x104, .aeOffset = 0, .seTarget = 50295, .aeTarget = 0, .write = SortHook::Write },
			Site{ .name = "sort high", .seFunction = kSeRebuild, .aeFunction = 0, .seOffset = 0x123, .aeOffset = 0, .seTarget = 50295, .aeTarget = 0, .write = SortHighHook::Write },
			Site{ .name = "kwform", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x188, .aeOffset = 0x193, .seTarget = 14150, .aeTarget = 14258, .write = KeywordFormHook::Write },
			Site{ .name = "mapcopy", .seFunction = 0, .aeFunction = kAeRebuild, .seOffset = 0, .aeOffset = 0x1AF, .seTarget = 0, .aeTarget = 51238, .write = MapCopyAeHook::Write },
			Site{ .name = "map reserve", .seFunction = kSeRebuild, .aeFunction = 0, .seOffset = 0x1AF, .aeOffset = 0, .seTarget = 50323, .aeTarget = 0, .write = MapReserveSeHook::Write },
			Site{ .name = "mapcopy", .seFunction = kSeRebuild, .aeFunction = 0, .seOffset = 0x1C8, .aeOffset = 0, .seTarget = 50305, .aeTarget = 0, .write = MapCopySeHook::Write },
			Site{ .name = "lookup", .seFunction = 0, .aeFunction = kAeRebuild, .seOffset = 0, .aeOffset = 0x1E1, .seTarget = 0, .aeTarget = 68220, .write = MapLookupAeHook::Write },
			Site{ .name = "lookup last", .seFunction = 0, .aeFunction = kAeRebuild, .seOffset = 0, .aeOffset = 0x254, .seTarget = 0, .aeTarget = 68220, .write = MapLookupLastAeHook::Write },
			Site{ .name = "lookup", .seFunction = kSeRebuild, .aeFunction = 0, .seOffset = 0x1E0, .aeOffset = 0, .seTarget = 50307, .aeTarget = 0, .write = MapLookupSeHook::Write },
			Site{ .name = "mapfree", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x204, .aeOffset = 0x2B4, .seTarget = 17838, .aeTarget = 18251, .write = MapDestroyHook::Write },
			Site{ .name = "populate", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x22D, .aeOffset = 0x2C8, .seTarget = 50313, .aeTarget = 51227, .write = PopulateHook::Write, .chainable = true },
			Site{ .name = "getmember", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x25C, .aeOffset = 0x2FE, .seTarget = 80222, .aeTarget = 82245, .write = GetMemberHook::Write },
			Site{ .name = "finish list", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x2A6, .aeOffset = 0x350, .seTarget = 50322, .aeTarget = 51236, .write = FinishListHook::Write },
			Site{ .name = "finish menu", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x2AE, .aeOffset = 0x358, .seTarget = 50566, .aeTarget = 51458, .write = FinishMenuHook::Write },
			Site{ .name = "finish release", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x2CA, .aeOffset = 0x374, .seTarget = 80245, .aeTarget = 82270, .write = FinishReleaseHook::Write },
		};

		bool OnThisRuntime(const Site& a_site)
		{
			return (REL::Module::IsAE() ? a_site.aeFunction : a_site.seFunction) != 0;
		}

		std::uintptr_t SiteAddress(const Site& a_site)
		{
			const REL::Relocation<std::uintptr_t> site{ REL::RelocationID(a_site.seFunction, a_site.aeFunction),
				REL::Relocate(a_site.seOffset, a_site.aeOffset) };

			return site.address();
		}

		std::uintptr_t TargetAddress(const Site& a_site)
		{
			const REL::Relocation<std::uintptr_t> target{ REL::RelocationID(a_site.seTarget, a_site.aeTarget) };

			return target.address();
		}
	}

	void Install()
	{
		if (REL::Module::IsVR()) {
			logger::info("CraftConfirmProbe: VR is unsupported, no hooks installed");

			return;
		}
		const auto                          text = REL::Module::get().segment(REL::Segment::textx);
		const std::span<const std::uint8_t> code{ text.pointer<const std::uint8_t>(), text.size() };
		std::size_t                         hooked = 0;
		std::vector<const Site*>            chained;
		for (const auto& site : kSites | std::views::filter(OnThisRuntime)) {
			const auto address = SiteAddress(site);
			if (address < text.address() || address + 5 > text.address() + text.size()) {
				logger::warn("CraftConfirmProbe: {} site is outside the code segment; no hooks installed", site.name);

				return;
			}
			const auto bytes = code.subspan(address - text.address()).first<5>();
			const auto target = DecodeCallTarget(bytes, address);
			const bool hookedElsewhere = target && (*target < text.address() || *target >= text.address() + text.size());
			if (hookedElsewhere && site.chainable) {
				chained.push_back(&site);
				continue;
			}
			if (target != TargetAddress(site)) {
				logger::warn("CraftConfirmProbe: {} site holds {:02X} {:02X} {:02X} {:02X} {:02X}, not the expected call; no hooks installed",
					site.name, bytes[0], bytes[1], bytes[2], bytes[3], bytes[4]);

				return;
			}
		}
		for (const auto* site : chained) {
			logger::info("CraftConfirmProbe: {} site already calls into another plugin; chaining onto it", site->name);
		}
		for (const auto& site : kSites | std::views::filter(OnThisRuntime)) {
			site.write(SiteAddress(site));
			++hooked;
		}
		logger::info("CraftConfirmProbe: hooked {} call sites", hooked);
	}

	void BeginCraft()
	{
		auto& state = Get();
		state.tally.Clear();
		state.craftOpen = true;
	}

	void EndCraft(std::int64_t a_confirmNs)
	{
		auto& state = Get();
		state.craftOpen = false;
		if (state.tally.Empty()) {
			return;
		}
		logger::debug("{}", FormatCraftLine(state.tally, a_confirmNs));
		state.tally.Clear();
	}
}
