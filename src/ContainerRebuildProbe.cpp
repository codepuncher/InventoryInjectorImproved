#include "PCH.h"

#include "ContainerRebuildProbe.h"

#include "ContainerStepTally.h"
#include "CraftStepTally.h"
#include "FrameProbe.h"
#include "PerkEntryProbe.h"

#include <array>
#include <bit>
#include <chrono>
#include <ranges>  // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl
#include <span>
#include <string_view>

namespace InventoryInjectorImproved::ContainerRebuildProbe
{
	namespace
	{
		ContainerStepTally& Tally()
		{
			static ContainerStepTally tally;

			return tally;
		}

		bool ShouldTime()
		{
			return spdlog::should_log(spdlog::level::debug) && FrameProbe::OnMainThread();
		}

		std::int64_t ElapsedNs(std::chrono::steady_clock::time_point a_start)
		{
			return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - a_start).count();
		}

		int& RebuildDepth()
		{
			static int depth = 0;

			return depth;
		}

		class RebuildScope
		{
		public:
			RebuildScope() { ++RebuildDepth(); }
			~RebuildScope() { --RebuildDepth(); }
			RebuildScope(const RebuildScope&) = delete;
			RebuildScope(RebuildScope&&) = delete;
			RebuildScope& operator=(const RebuildScope&) = delete;
			RebuildScope& operator=(RebuildScope&&) = delete;

		private:
			PerkEntryProbe::RequestScope perks_;
		};

		void Report()
		{
			auto& tally = Tally();
			logger::debug("{}", FormatContainerLine(tally));
			tally.Clear();
		}

		template <ContainerStep S, class F, int Site = 0>
		struct StepHook;

		template <ContainerStep S, class R, class... Args, int Site>
		struct StepHook<S, R(Args...), Site>
		{
			static inline REL::Relocation<R(Args...)> original;

			static R Thunk(Args... a_args)
			{
				if (!ShouldTime()) {
					return original(a_args...);
				}
				if constexpr (S == ContainerStep::Rebuild) {
					const RebuildScope scope;

					return Timed(a_args...);
				}
				if (RebuildDepth() == 0) {
					return original(a_args...);
				}

				return Timed(a_args...);
			}

			static R Timed(Args... a_args)
			{
				const auto perk0 = PerkEntryProbe::CountedNs();
				const auto t0 = std::chrono::steady_clock::now();
				if constexpr (std::is_void_v<R>) {
					original(a_args...);
					Finish(t0, perk0);
				} else {
					R result = original(a_args...);
					Finish(t0, perk0);

					return result;
				}
			}

			static void Finish(std::chrono::steady_clock::time_point a_start, std::int64_t a_perkStart)
			{
				Tally().Add(S, ElapsedNs(a_start), PerkEntryProbe::CountedNs() - a_perkStart);
				if constexpr (S == ContainerStep::Rebuild) {
					Report();
				}
			}

			static void Write(std::uintptr_t a_site)
			{
				original = SKSE::GetTrampoline().write_call<5>(a_site, Thunk);
			}
		};

		template <int Site>
		using RebuildHook = StepHook<ContainerStep::Rebuild, void(RE::ContainerMenu*), Site>;
		using PartialHook = StepHook<ContainerStep::Partial, void(RE::ContainerMenu*)>;
		using FillSeHook = StepHook<ContainerStep::Fill, void(RE::ContainerMenu*)>;
		template <int Site>
		using FillAeHook = StepHook<ContainerStep::Fill, void(RE::ItemList*, void*, void*), Site>;
		using RefsHook = StepHook<ContainerStep::Refs, void(RE::ContainerMenu*)>;
		using SortHook = StepHook<ContainerStep::Sort, void(RE::ItemList*, void*)>;
		using EnabledSeHook = StepHook<ContainerStep::Enabled, void(void*, void*)>;
		using EnabledAeHook = StepHook<ContainerStep::Enabled, std::uint32_t(void*, RE::ItemList::Item*)>;
		using MarkHook = StepHook<ContainerStep::Mark, void(void*, void*)>;
		using BestInClassHook = StepHook<ContainerStep::BestInClass, std::uint32_t(void*, RE::ItemList::Item*)>;
		using BestInClassFinishHook = StepHook<ContainerStep::BestInClassFinish, void(void*)>;
		using SelectHook = StepHook<ContainerStep::Select, void(void*, void*, RE::ItemList*)>;
		using InvalidateSeHook = StepHook<ContainerStep::Invalidate, void(RE::ItemList*)>;
		using InvalidateAeHook = StepHook<ContainerStep::Invalidate, void(RE::GFxMovieView*, const char*, void*)>;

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

		constexpr std::uint64_t kSeMessage = 50197;
		constexpr std::uint64_t kAeMessage = 51126;
		constexpr std::uint64_t kSeRebuild = 50215;
		constexpr std::uint64_t kAeRebuild = 51144;

		constexpr std::array kSites{
			Site{ .name = "rebuild 1", .seFunction = kSeMessage, .aeFunction = kAeMessage, .seOffset = 0x1AB, .aeOffset = 0x1E5, .seTarget = kSeRebuild, .aeTarget = kAeRebuild, .write = RebuildHook<0>::Write },
			Site{ .name = "rebuild 2", .seFunction = kSeMessage, .aeFunction = kAeMessage, .seOffset = 0x1D7, .aeOffset = 0x21D, .seTarget = kSeRebuild, .aeTarget = kAeRebuild, .write = RebuildHook<1>::Write },
			Site{ .name = "rebuild 3", .seFunction = kSeMessage, .aeFunction = kAeMessage, .seOffset = 0x203, .aeOffset = 0x255, .seTarget = kSeRebuild, .aeTarget = kAeRebuild, .write = RebuildHook<2>::Write },
			Site{ .name = "rebuild 4", .seFunction = kSeMessage, .aeFunction = kAeMessage, .seOffset = 0x3CD, .aeOffset = 0x50E, .seTarget = kSeRebuild, .aeTarget = kAeRebuild, .write = RebuildHook<3>::Write },
			Site{ .name = "rebuild 5", .seFunction = kSeMessage, .aeFunction = kAeMessage, .seOffset = 0x9EC, .aeOffset = 0xE1A, .seTarget = kSeRebuild, .aeTarget = kAeRebuild, .write = RebuildHook<4>::Write },
			Site{ .name = "partial", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x25, .aeOffset = 0x31, .seTarget = 50217, .aeTarget = 51146, .write = PartialHook::Write },
			Site{ .name = "fill", .seFunction = kSeRebuild, .aeFunction = 0, .seOffset = 0x2C, .aeOffset = 0, .seTarget = 50216, .aeTarget = 0, .write = FillSeHook::Write },
			Site{ .name = "fill player", .seFunction = 0, .aeFunction = kAeRebuild, .seOffset = 0, .aeOffset = 0xF1, .seTarget = 0, .aeTarget = 51156, .write = FillAeHook<0>::Write },
			Site{ .name = "fill container", .seFunction = 0, .aeFunction = kAeRebuild, .seOffset = 0, .aeOffset = 0x10F, .seTarget = 0, .aeTarget = 51156, .write = FillAeHook<1>::Write },
			Site{ .name = "refs", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x34, .aeOffset = 0x13B, .seTarget = 50218, .aeTarget = 51147, .write = RefsHook::Write },
			Site{ .name = "sort", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x88, .aeOffset = 0x18A, .seTarget = 50234, .aeTarget = 51163, .write = SortHook::Write },
			Site{ .name = "enabled", .seFunction = kSeRebuild, .aeFunction = 0, .seOffset = 0x13E, .aeOffset = 0, .seTarget = 50232, .aeTarget = 0, .write = EnabledSeHook::Write },
			Site{ .name = "enabled", .seFunction = 0, .aeFunction = kAeRebuild, .seOffset = 0, .aeOffset = 0x458, .seTarget = 0, .aeTarget = 51118, .write = EnabledAeHook::Write },
			Site{ .name = "mark", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x159, .aeOffset = 0x47E, .seTarget = 50231, .aeTarget = 51160, .write = MarkHook::Write },
			Site{ .name = "bic", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x1BB, .aeOffset = 0x4B7, .seTarget = 50954, .aeTarget = 51831, .write = BestInClassHook::Write },
			Site{ .name = "bicfinish", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x1D6, .aeOffset = 0x4CE, .seTarget = 50955, .aeTarget = 51832, .write = BestInClassFinishHook::Write },
			Site{ .name = "select", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x1F3, .aeOffset = 0x4EB, .seTarget = 50938, .aeTarget = 51815, .write = SelectHook::Write },
			Site{ .name = "invld", .seFunction = kSeRebuild, .aeFunction = 0, .seOffset = 0x1FC, .aeOffset = 0, .seTarget = 50097, .aeTarget = 0, .write = InvalidateSeHook::Write },
			Site{ .name = "invld", .seFunction = 0, .aeFunction = kAeRebuild, .seOffset = 0, .aeOffset = 0x53C, .seTarget = 0, .aeTarget = 82640, .write = InvalidateAeHook::Write },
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
			logger::info("ContainerRebuildProbe: VR is unsupported, no hooks installed");

			return;
		}
		const auto  text = REL::Module::get().segment(REL::Segment::textx);
		std::size_t hooked = 0;
		for (const auto& site : kSites | std::views::filter(OnThisRuntime)) {
			const auto address = SiteAddress(site);
			if (address < text.address() || address + 5 > text.address() + text.size()) {
				logger::warn("ContainerRebuildProbe: {} site is outside the code segment; skipping it", site.name);
				continue;
			}
			const std::span<const std::uint8_t, 5> bytes{ std::bit_cast<const std::uint8_t*>(address), 5 };
			if (DecodeCallTarget(bytes, address) != TargetAddress(site)) {
				logger::warn("ContainerRebuildProbe: {} site holds {:02X} {:02X} {:02X} {:02X} {:02X}, not the expected call; skipping it",
					site.name, bytes[0], bytes[1], bytes[2], bytes[3], bytes[4]);
				continue;
			}
			site.write(address);
			++hooked;
		}
		logger::info("ContainerRebuildProbe: hooked {} call sites", hooked);
	}
}
