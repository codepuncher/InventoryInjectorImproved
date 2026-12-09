#include "PCH.h"

#include "CraftConfirmProbe.h"

#include "CraftStepTally.h"
#include "FrameProbe.h"

#include <array>
#include <chrono>
#include <span>
#include <string_view>
#include <type_traits>  // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl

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

		template <CraftStep S, class F>
		struct StepHook;

		template <CraftStep S, class R, class... Args>
		struct StepHook<S, R(Args...)>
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
		};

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
		for (const auto& site : kSites) {
			const auto address = SiteAddress(site);
			if (address < text.address() || address + 5 > text.address() + text.size()) {
				logger::warn("CraftConfirmProbe: {} site is outside the code segment; no hooks installed", site.name);

				return;
			}
			const auto bytes = code.subspan(address - text.address()).first<5>();
			if (DecodeCallTarget(bytes, address) != TargetAddress(site)) {
				logger::warn("CraftConfirmProbe: {} site holds {:02X} {:02X} {:02X} {:02X} {:02X}, not the expected call; no hooks installed",
					site.name, bytes[0], bytes[1], bytes[2], bytes[3], bytes[4]);

				return;
			}
		}
		for (const auto& site : kSites) {
			site.write(SiteAddress(site));
		}
		logger::info("CraftConfirmProbe: hooked {} call sites", kSites.size());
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
