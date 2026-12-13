#include "PCH.h"

#include "CraftConfirmProbe.h"

#include "CraftStepTally.h"
#include "FrameProbe.h"
#include "PerkEntryProbe.h"  // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl

#include <algorithm>  // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl
#include <array>
#include <bit>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <format>    // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl
#include <iterator>  // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl
#include <optional>  // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl
#include <ranges>    // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl
#include <span>
#include <string>  // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl
#include <string_view>
#include <type_traits>  // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl
#include <utility>      // NOLINT(readability-duplicate-include): clang-tidy false positive on Linux clang-cl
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
		using ListGetHook = StepHook<CraftStep::ListGet, bool(void*, void*, const char*, RE::GFxValue*, bool)>;
		using ListResizeHook = StepHook<CraftStep::ListResize, bool(void*, void*, std::uint32_t)>;
		using NameHook = StepHook<CraftStep::Name, const char*(RE::TESForm*)>;
		template <int Site>
		using SetMemberHook = StepHook<CraftStep::SetMember, bool(void*, void*, const char*, const RE::GFxValue&, bool), Site>;
		using PushBackHook = StepHook<CraftStep::PushBack, bool(void*, void*, const RE::GFxValue&)>;
		using ReleaseHook = StepHook<CraftStep::Release, void(void*, RE::GFxValue*, void*)>;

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
			bool skippable{ false };
		};

		constexpr std::uint64_t kSeCraft = 50476;
		constexpr std::uint64_t kAeCraft = 51369;
		constexpr std::uint64_t kSeRebuild = 50510;
		constexpr std::uint64_t kAeRebuild = 51401;
		constexpr std::uint64_t kSePopulate = 50313;
		constexpr std::uint64_t kAePopulate = 51227;
		constexpr std::uint64_t kSeFill = 50511;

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
			Site{ .name = "populate", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x22D, .aeOffset = 0x2C8, .seTarget = kSePopulate, .aeTarget = kAePopulate, .write = PopulateHook::Write, .chainable = true },
			Site{ .name = "getmember", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x25C, .aeOffset = 0x2FE, .seTarget = 80222, .aeTarget = 82245, .write = GetMemberHook::Write },
			Site{ .name = "finish list", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x2A6, .aeOffset = 0x350, .seTarget = 50322, .aeTarget = 51236, .write = FinishListHook::Write },
			Site{ .name = "finish menu", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x2AE, .aeOffset = 0x358, .seTarget = 50566, .aeTarget = 51458, .write = FinishMenuHook::Write },
			Site{ .name = "finish release", .seFunction = kSeRebuild, .aeFunction = kAeRebuild, .seOffset = 0x2CA, .aeOffset = 0x374, .seTarget = 80245, .aeTarget = 82270, .write = FinishReleaseHook::Write },
			Site{ .name = "getlist", .seFunction = kSePopulate, .aeFunction = kAePopulate, .seOffset = 0x5A, .aeOffset = 0x5B, .seTarget = 80222, .aeTarget = 82245, .write = ListGetHook::Write, .skippable = true },
			Site{ .name = "resize", .seFunction = kSePopulate, .aeFunction = kAePopulate, .seOffset = 0x6A, .aeOffset = 0x6B, .seTarget = 80261, .aeTarget = 82285, .write = ListResizeHook::Write, .skippable = true },
			Site{ .name = "name", .seFunction = kSeFill, .aeFunction = kAePopulate, .seOffset = 0x28, .aeOffset = 0xC4, .seTarget = 14548, .aeTarget = 14720, .write = NameHook::Write, .skippable = true },
			Site{ .name = "setmember text", .seFunction = kSeFill, .aeFunction = kAePopulate, .seOffset = 0x60, .aeOffset = 0xF9, .seTarget = 80268, .aeTarget = 82292, .write = SetMemberHook<0>::Write, .skippable = true },
			Site{ .name = "setmember second", .seFunction = kSeFill, .aeFunction = kAePopulate, .seOffset = 0xC5, .aeOffset = 0x15B, .seTarget = 80268, .aeTarget = 82292, .write = SetMemberHook<1>::Write, .skippable = true },
			Site{ .name = "setmember third", .seFunction = kSeFill, .aeFunction = kAePopulate, .seOffset = 0x126, .aeOffset = 0x1B9, .seTarget = 80268, .aeTarget = 82292, .write = SetMemberHook<2>::Write, .skippable = true },
			Site{ .name = "pushback", .seFunction = kSePopulate, .aeFunction = kAePopulate, .seOffset = 0xEF, .aeOffset = 0x1E7, .seTarget = 80248, .aeTarget = 82273, .write = PushBackHook::Write, .skippable = true },
			Site{ .name = "release", .seFunction = kSePopulate, .aeFunction = kAePopulate, .seOffset = 0x10F, .aeOffset = 0x203, .seTarget = 80245, .aeTarget = 82270, .write = ReleaseHook::Write, .skippable = true },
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

		bool& Installed()
		{
			static bool installed = false;

			return installed;
		}

		std::array<std::uintptr_t, kSites.size()>& Written()
		{
			static std::array<std::uintptr_t, kSites.size()> written{};

			return written;
		}

		std::uintptr_t CallTargetAt(std::uintptr_t a_site)
		{
			const std::span<const std::uint8_t, 5> bytes{ std::bit_cast<const std::uint8_t*>(a_site), 5 };

			return DecodeCallTarget(bytes, a_site).value_or(0);
		}

		std::string ModuleName(std::uintptr_t a_address)
		{
			REX::W32::MEMORY_BASIC_INFORMATION info{};
			if (REX::W32::VirtualQuery(std::bit_cast<const void*>(a_address), &info, sizeof(info)) == 0) {
				return "unknown module";
			}
			std::array<char, 260> path{};
			const auto            length = REX::W32::GetModuleFileNameA(static_cast<REX::W32::HMODULE>(info.allocationBase), path.data(),
				static_cast<std::uint32_t>(path.size()));
			if (length == 0) {
				return "unknown module";
			}

			return std::filesystem::path(std::string_view(path.data(), length)).filename().string();
		}

		bool IsReadable(std::uintptr_t a_address, std::size_t a_size)
		{
			constexpr std::uint32_t            kMemCommit = 0x1000U;
			constexpr std::uint32_t            kPageNoAccessOrGuard = 0x101U;
			REX::W32::MEMORY_BASIC_INFORMATION info{};
			if (a_address == 0 || REX::W32::VirtualQuery(std::bit_cast<const void*>(a_address), &info, sizeof(info)) == 0) {
				return false;
			}
			const auto regionEnd = std::bit_cast<std::uintptr_t>(info.baseAddress) + info.regionSize;

			return info.state == kMemCommit && (info.protect & kPageNoAccessOrGuard) == 0 && a_address + a_size <= regionEnd;
		}

		std::optional<std::uintptr_t> NextHop(std::uintptr_t a_address)
		{
			constexpr std::size_t kWindow = 16;
			if (!IsReadable(a_address, kWindow)) {
				return std::nullopt;
			}
			const std::span<const std::uint8_t, kWindow> code{ std::bit_cast<const std::uint8_t*>(a_address), kWindow };
			const auto                                   read = [&](std::size_t a_offset, auto a_value) {
				std::memcpy(&a_value, code.subspan(a_offset, sizeof(a_value)).data(), sizeof(a_value));
				return a_value;
			};
			if (code[0] == 0xFF && code[1] == 0x25) {
				const auto slot = a_address + 6 + static_cast<std::intptr_t>(read(2, std::int32_t{ 0 }));
				if (!IsReadable(slot, sizeof(std::uintptr_t))) {
					return std::nullopt;
				}
				std::uintptr_t destination{ 0 };
				std::memcpy(&destination, std::bit_cast<const void*>(slot), sizeof(destination));
				return destination;
			}
			if (code[0] == 0xE9) {
				return a_address + 5 + static_cast<std::intptr_t>(read(1, std::int32_t{ 0 }));
			}
			if (code[0] == 0x48 && code[1] == 0xB8 && code[10] == 0xFF && code[11] == 0xE0) {
				return read(2, std::uintptr_t{ 0 });
			}

			return std::nullopt;
		}

		std::string DescribeStub(std::uintptr_t a_address)
		{
			constexpr std::size_t kStubSize = 128;
			if (!IsReadable(a_address, kStubSize)) {
				return {};
			}
			const std::span<const std::uint8_t, kStubSize> code{ std::bit_cast<const std::uint8_t*>(a_address), kStubSize };
			std::string                                    out = std::format("stub {::02X}", code);
			for (std::size_t i = 0; i + 10 <= code.size(); ++i) {
				std::uintptr_t referenced{ 0 };
				if ((code[i] == 0x48 || code[i] == 0x49) && code[i + 1] >= 0xB8 && code[i + 1] <= 0xBF) {
					std::memcpy(&referenced, code.subspan(i + 2, sizeof(referenced)).data(), sizeof(referenced));
				} else if (code[i] == 0xE8 || (code[i] == 0xFF && code[i + 1] == 0x15)) {
					const std::size_t length = code[i] == 0xE8 ? 5 : 6;
					std::int32_t      rel{ 0 };
					std::memcpy(&rel, code.subspan(i + length - 4, sizeof(rel)).data(), sizeof(rel));
					referenced = a_address + i + length + static_cast<std::intptr_t>(rel);
					if (code[i] == 0xFF && IsReadable(referenced, sizeof(referenced))) {
						std::memcpy(&referenced, std::bit_cast<const void*>(referenced), sizeof(referenced));
					}
				}
				if (referenced == 0 || !IsReadable(referenced, 1)) {
					continue;
				}
				out += std::format(" | +{:X} refs {:X} in {}", i, referenced, ModuleName(referenced));
			}

			return out;
		}

		std::string DescribeChain(std::uintptr_t a_target)
		{
			constexpr int kMaxHops = 6;
			std::string   chain;
			auto          address = a_target;
			for (int hop = 0; hop < kMaxHops; ++hop) {
				if (!IsReadable(address, 16)) {
					chain += std::format("{:X} unreadable", address);
					break;
				}
				const std::span<const std::uint8_t, 8> head{ std::bit_cast<const std::uint8_t*>(address), 8 };
				chain += std::format("{:X} in {} {::02X} -> ", address, ModuleName(address), head);
				const auto next = NextHop(address);
				if (!next) {
					chain += DescribeStub(address);
					break;
				}
				address = *next;
			}

			return chain;
		}

		using SkseSetDataFn = const char*(RE::GFxValue*, void*, RE::CraftingSubMenus::ConstructibleObjectMenu*);

		std::uintptr_t& SkseSetDataOriginal()
		{
			static std::uintptr_t original{ 0 };

			return original;
		}

		const char* SkseSetDataThunk(RE::GFxValue* a_entry, void* a_data, RE::CraftingSubMenus::ConstructibleObjectMenu* a_menu)
		{
			auto* const original = std::bit_cast<SkseSetDataFn*>(SkseSetDataOriginal());
			if (!ShouldTime()) {
				return original(a_entry, a_data, a_menu);
			}
			const auto  t0 = std::chrono::steady_clock::now();
			const auto* result = original(a_entry, a_data, a_menu);
			Get().tally.Add(CraftStep::Name, ElapsedNs(t0));

			return result;
		}

		struct PartRow
		{
			std::uint32_t count{ 0 };
			std::int64_t  ns{ 0 };
		};

		enum class SksePart : std::uint8_t
		{
			Standard,
			Inventory,
			Magic,
		};

		std::array<PartRow, 3>& SkseParts()
		{
			static std::array<PartRow, 3> parts{};

			return parts;
		}

		template <SksePart P, class F>
		struct SkseCallHook;

		template <SksePart P, class... Args>
		struct SkseCallHook<P, void(Args...)>
		{
			static inline std::uintptr_t original{ 0 };

			static void Thunk(Args... a_args)
			{
				auto* const function = std::bit_cast<void (*)(Args...)>(original);
				if (!ShouldTime()) {
					function(a_args...);
					return;
				}
				const auto t0 = std::chrono::steady_clock::now();
				if constexpr (P == SksePart::Inventory) {
					const PerkEntryProbe::RequestScope scope;
					function(a_args...);
				} else {
					function(a_args...);
				}
				auto& row = SkseParts()[static_cast<std::size_t>(P)];
				row.count += 1;
				row.ns += ElapsedNs(t0);
			}
		};

		using SkseStandardHook = SkseCallHook<SksePart::Standard, void(void*, void*, void*)>;
		using SkseInventoryHook = SkseCallHook<SksePart::Inventory, void(void*, void*, void*)>;
		using SkseMagicHook = SkseCallHook<SksePart::Magic, void(void*, void*, void*, bool, bool)>;

		constexpr std::size_t kMaxInventoryPlugins = 8;

		struct PluginSlot
		{
			std::uintptr_t original{ 0 };
			std::string    module;
			PartRow        row;
		};

		std::array<PluginSlot, kMaxInventoryPlugins>& PluginSlots()
		{
			static std::array<PluginSlot, kMaxInventoryPlugins> slots{};

			return slots;
		}

		template <std::size_t K>
		void PluginThunk(void* a_view, void* a_item, void* a_data)
		{
			auto&       slot = std::get<K>(PluginSlots());
			auto* const function = std::bit_cast<void (*)(void*, void*, void*)>(slot.original);
			if (!ShouldTime()) {
				function(a_view, a_item, a_data);
				return;
			}
			const auto t0 = std::chrono::steady_clock::now();
			function(a_view, a_item, a_data);
			slot.row.count += 1;
			slot.row.ns += ElapsedNs(t0);
		}

		template <std::size_t... K>
		std::array<std::uintptr_t, sizeof...(K)> PluginThunkTable([[maybe_unused]] std::index_sequence<K...> a_indices)
		{
			return { std::bit_cast<std::uintptr_t>(&PluginThunk<K>)... };
		}

		std::uintptr_t ModuleBase(std::uintptr_t a_address)
		{
			REX::W32::MEMORY_BASIC_INFORMATION info{};
			if (REX::W32::VirtualQuery(std::bit_cast<const void*>(a_address), &info, sizeof(info)) == 0) {
				return 0;
			}

			return std::bit_cast<std::uintptr_t>(info.allocationBase);
		}

		bool RetargetCall(std::uintptr_t a_site, std::uintptr_t a_expected, std::uintptr_t a_thunk, std::uintptr_t& a_original)
		{
			if (!IsReadable(a_site, 5) || CallTargetAt(a_site) != a_expected) {
				return false;
			}
			const auto distance = static_cast<std::intptr_t>(a_thunk) - static_cast<std::intptr_t>(a_site + 5);
			if (!std::in_range<std::int32_t>(distance)) {
				return false;
			}
			std::int32_t oldRel{ 0 };
			std::memcpy(&oldRel, std::bit_cast<const void*>(a_site + 1), sizeof(oldRel));
			const auto newRel = static_cast<std::int32_t>(distance);
			a_original = a_expected;

			return REL::safe_write(a_site + 1, &newRel, sizeof(newRel), &oldRel, sizeof(oldRel));
		}

		void SplitSkseSetData(std::uintptr_t a_setData)
		{
			constexpr std::uintptr_t kSetDataRva = 0x14780;
			const auto               base = ModuleBase(a_setData);
			if (base == 0 || a_setData - base != kSetDataRva) {
				logger::warn("CraftConfirmProbe: SKSE's crafting hook is not at the expected offset; its parts are not timed");

				return;
			}
			const bool standard = RetargetCall(base + 0x1495D, base + 0x836E0, std::bit_cast<std::uintptr_t>(&SkseStandardHook::Thunk),
				SkseStandardHook::original);
			const bool inventory = RetargetCall(base + 0x1496E, base + 0x86940, std::bit_cast<std::uintptr_t>(&SkseInventoryHook::Thunk),
				SkseInventoryHook::original);
			const bool magic = RetargetCall(base + 0x14985, base + 0x83BA0, std::bit_cast<std::uintptr_t>(&SkseMagicHook::Thunk),
				SkseMagicHook::original);
			logger::info("CraftConfirmProbe: SKSE parts timed: standard {}, inventory {}, magic {}", standard, inventory, magic);

			constexpr std::uintptr_t              kListLoadRva = 0x1498A;
			constexpr std::array<std::uint8_t, 3> kMovRcxRip{ 0x48, 0x8B, 0x0D };
			const auto                            load = base + kListLoadRva;
			if (!IsReadable(load, 7)) {
				return;
			}
			const std::span<const std::uint8_t, 7> loadCode{ std::bit_cast<const std::uint8_t*>(load), 7 };
			if (!std::ranges::equal(loadCode.first<3>(), kMovRcxRip)) {
				logger::warn("CraftConfirmProbe: SKSE's inventory plugin loop has an unexpected layout; plugins are not timed");

				return;
			}
			std::int32_t rel{ 0 };
			std::memcpy(&rel, loadCode.last<4>().data(), sizeof(rel));
			const auto     headSlot = load + 7 + static_cast<std::intptr_t>(rel);
			std::uintptr_t head{ 0 };
			if (!IsReadable(headSlot, sizeof(head))) {
				return;
			}
			std::memcpy(&head, std::bit_cast<const void*>(headSlot), sizeof(head));
			static const auto thunks = PluginThunkTable(std::make_index_sequence<kMaxInventoryPlugins>{});
			std::size_t       wrapped = 0;
			std::uintptr_t    node{ 0 };
			if (!IsReadable(head, sizeof(node))) {
				return;
			}
			std::memcpy(&node, std::bit_cast<const void*>(head), sizeof(node));
			constexpr std::uintptr_t kCallbackOffset = 0x10;
			while (node != head && wrapped < kMaxInventoryPlugins && IsReadable(node, kCallbackOffset + sizeof(std::uintptr_t))) {
				std::uintptr_t callback{ 0 };
				std::memcpy(&callback, std::bit_cast<const void*>(node + kCallbackOffset), sizeof(callback));
				if (callback != 0) {
					auto& slot = *std::next(PluginSlots().begin(), static_cast<std::ptrdiff_t>(wrapped));
					slot.original = callback;
					slot.module = ModuleName(callback);
					const auto thunk = *std::next(thunks.begin(), static_cast<std::ptrdiff_t>(wrapped));
					if (REL::safe_write(node + kCallbackOffset, &thunk, sizeof(thunk), &callback, sizeof(callback))) {
						logger::info("CraftConfirmProbe: timing inventory plugin callback from {}", slot.module);
						++wrapped;
					}
				}
				std::memcpy(&node, std::bit_cast<const void*>(node), sizeof(node));
			}
		}

		std::string FormatSkseLine()
		{
			const auto  ms = [](std::int64_t a_ns) { return static_cast<double>(a_ns) / 1'000'000.0; };
			const auto& parts = SkseParts();
			std::string line = std::format("I5 craftprobe skse: standard {}x {:.1f} | inventory {}x {:.1f} | magic {}x {:.1f} | plugins",
				parts[0].count, ms(parts[0].ns), parts[1].count, ms(parts[1].ns), parts[2].count, ms(parts[2].ns));
			for (const auto& slot : PluginSlots() | std::views::filter([](const PluginSlot& a_slot) { return a_slot.original != 0; })) {
				line += std::format(" {} {}x {:.1f}", slot.module, slot.row.count, ms(slot.row.ns));
			}

			return line;
		}

		void ClearSkseRows()
		{
			SkseParts() = {};
			for (auto& slot : PluginSlots()) {
				slot.row = {};
			}
		}

		void WrapSkseCraftingStub()
		{
			static bool tried = false;
			if (tried || !Installed()) {
				return;
			}
			tried = true;
			const auto site = std::ranges::find(kSites, std::string_view{ "name" }, &Site::name);
			if (site == kSites.end() || !OnThisRuntime(*site)) {
				return;
			}
			const auto address = SiteAddress(*site);
			if (!IsReadable(address, 5) || *std::bit_cast<const std::uint8_t*>(address) != 0xE9) {
				return;
			}
			const auto                             veneer = NextHop(address);
			const auto                             stub = veneer ? NextHop(*veneer) : std::nullopt;
			constexpr std::array<std::uint8_t, 12> kStubHead{ 0x48, 0x8D, 0x4D, 0xC8, 0x48, 0x89, 0xDA, 0x4D, 0x89, 0xF0, 0x48, 0xB8 };
			constexpr std::array<std::uint8_t, 2>  kCallRax{ 0xFF, 0xD0 };
			constexpr std::size_t                  kStubSize = kStubHead.size() + sizeof(std::uintptr_t) + kCallRax.size();
			if (!stub || !IsReadable(*stub, kStubSize)) {
				logger::warn("CraftConfirmProbe: name site jumps somewhere unreadable; SKSE's crafting hook is not timed");

				return;
			}
			const std::span<const std::uint8_t, kStubSize> code{ std::bit_cast<const std::uint8_t*>(*stub), kStubSize };
			if (!std::ranges::equal(code.first<kStubHead.size()>(), kStubHead) || !std::ranges::equal(code.last<kCallRax.size()>(), kCallRax)) {
				logger::warn("CraftConfirmProbe: name site stub has an unexpected layout; SKSE's crafting hook is not timed");

				return;
			}
			const auto     slot = *stub + kStubHead.size();
			std::uintptr_t original{ 0 };
			std::memcpy(&original, std::bit_cast<const void*>(slot), sizeof(original));
			SkseSetDataOriginal() = original;
			const auto thunk = std::bit_cast<std::uintptr_t>(&SkseSetDataThunk);
			if (!REL::safe_write(slot, &thunk, sizeof(thunk), &original, sizeof(original))) {
				logger::warn("CraftConfirmProbe: could not retarget the name site stub; SKSE's crafting hook is not timed");

				return;
			}
			logger::info("CraftConfirmProbe: timing {} as name", ModuleName(original));
			SplitSkseSetData(original);
		}

		void ReportRehookedSites()
		{
			static bool reported = false;
			if (reported) {
				return;
			}
			reported = true;
			if (!Installed()) {
				return;
			}
			for (const auto& [site, written] : std::views::zip(kSites, Written())) {
				if (written == 0 || CallTargetAt(SiteAddress(site)) == written) {
					continue;
				}
				const auto                              address = SiteAddress(site);
				const auto                              target = CallTargetAt(address);
				const std::span<const std::uint8_t, 48> around{ std::bit_cast<const std::uint8_t*>(address - 16), 48 };
				logger::warn("CraftConfirmProbe: {} site was rehooked after install: {} | bytes from site-16: {::02X}", site.name,
					DescribeChain(target != 0 ? target : address), around);
			}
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
		std::vector<const Site*>            skipped;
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
			if (target != TargetAddress(site) && site.skippable) {
				logger::warn("CraftConfirmProbe: {} site holds {:02X} {:02X} {:02X} {:02X} {:02X}, not the expected call; skipping it",
					site.name, bytes[0], bytes[1], bytes[2], bytes[3], bytes[4]);
				skipped.push_back(&site);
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
		for (auto&& [site, written] : std::views::zip(kSites, Written())) {
			if (!OnThisRuntime(site) || std::ranges::contains(skipped, &site)) {
				continue;
			}
			const auto address = SiteAddress(site);
			site.write(address);
			written = CallTargetAt(address);
			++hooked;
		}
		Installed() = true;
		logger::info("CraftConfirmProbe: hooked {} call sites", hooked);
	}

	void BeginCraft()
	{
		WrapSkseCraftingStub();
		auto& state = Get();
		state.tally.Clear();
		ClearSkseRows();
		state.craftOpen = true;
	}

	void EndCraft(std::int64_t a_confirmNs)
	{
		auto& state = Get();
		state.craftOpen = false;
		ReportRehookedSites();
		if (state.tally.Empty()) {
			return;
		}
		logger::debug("{}", FormatCraftLine(state.tally, a_confirmNs));
		logger::debug("{}", FormatSkseLine());
		state.tally.Clear();
		ClearSkseRows();
	}
}
