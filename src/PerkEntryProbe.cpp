#include "PCH.h"

#include "PerkEntryProbe.h"

#include "FrameProbe.h"
#include "PerkTally.h"

#include <cstring>
#include <span>
#include <vector>

namespace InventoryInjectorImproved::PerkEntryProbe
{
	namespace
	{
		using Arg = std::uintptr_t;
		using HandleEntryPointFn = void(std::uint32_t, RE::Actor*, Arg, Arg, Arg, Arg, Arg, Arg, Arg, Arg);
		using CheckConditionFiltersFn = bool(RE::BGSEntryPointPerkEntry*, std::uint32_t, void*);

		constexpr std::uint8_t kCallOpcode = 0xE8;
		constexpr std::uint8_t kJumpOpcode = 0xE9;
		constexpr std::size_t  kRel32Size = 5;
		constexpr std::size_t  kTopRows = 12;

		std::uint32_t& RequestDepth()
		{
			thread_local std::uint32_t depth = 0;

			return depth;
		}

		std::uint32_t& PerkDepth()
		{
			thread_local std::uint32_t depth = 0;

			return depth;
		}

		std::uint32_t& ConditionDepth()
		{
			thread_local std::uint32_t depth = 0;

			return depth;
		}

		struct Tallies
		{
			PerkTally entryPoints;
			PerkTally perks;
		};

		Tallies& State()
		{
			static Tallies tallies;

			return tallies;
		}

		std::int64_t& Counted()
		{
			static std::int64_t ns = 0;

			return ns;
		}

		std::int64_t ElapsedNs(std::chrono::steady_clock::time_point a_start)
		{
			return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - a_start).count();
		}

		REL::Relocation<CheckConditionFiltersFn>& OriginalCheck()
		{
			static REL::Relocation<CheckConditionFiltersFn> original;

			return original;
		}

		bool CheckConditionFilters(RE::BGSEntryPointPerkEntry* a_entry, std::uint32_t a_numArgs, void* a_args)
		{
			if (RequestDepth() == 0 || PerkDepth() == 0 || ConditionDepth() != 0 || !spdlog::should_log(spdlog::level::debug) || !FrameProbe::OnMainThread()) {
				return OriginalCheck()(a_entry, a_numArgs, a_args);
			}
			++ConditionDepth();
			const auto t0 = std::chrono::steady_clock::now();
			const bool result = OriginalCheck()(a_entry, a_numArgs, a_args);
			const auto ns = ElapsedNs(t0);
			--ConditionDepth();
			State().perks.Add(a_entry->perk ? a_entry->perk->GetFormID() : 0, ns);

			return result;
		}

		REL::Relocation<HandleEntryPointFn>& Original()
		{
			static REL::Relocation<HandleEntryPointFn> original;

			return original;
		}

		/**
		 * No game call site passes this variadic function more than ten arguments.
		 */
		void HandleEntryPoint(std::uint32_t a_entryPoint, RE::Actor* a_owner, Arg a_3, Arg a_4, Arg a_5, Arg a_6, Arg a_7, Arg a_8, Arg a_9, Arg a_10)
		{
			if (RequestDepth() == 0 || PerkDepth() != 0 || !spdlog::should_log(spdlog::level::debug) || !FrameProbe::OnMainThread()) {
				Original()(a_entryPoint, a_owner, a_3, a_4, a_5, a_6, a_7, a_8, a_9, a_10);

				return;
			}
			++PerkDepth();
			const auto t0 = std::chrono::steady_clock::now();
			Original()(a_entryPoint, a_owner, a_3, a_4, a_5, a_6, a_7, a_8, a_9, a_10);
			const auto ns = ElapsedNs(t0);
			--PerkDepth();
			FrameProbe::NoteListStep(ListStep::PerkEntry, ns);
			Counted() += ns;
			State().entryPoints.Add(EntryPointKey(a_entryPoint, a_owner ? a_owner->GetFormID() : 0), ns);
		}

		struct Sites
		{
			std::vector<std::uintptr_t> calls;
			std::size_t                 jumps{ 0 };
		};

		Sites FindSites(std::uintptr_t a_target)
		{
			const auto                          text = REL::Module::get().segment(REL::Segment::textx);
			const std::span<const std::uint8_t> bytes{ text.pointer<const std::uint8_t>(), text.size() };
			Sites                               sites;
			for (std::size_t i = 0; i + kRel32Size <= bytes.size(); ++i) {
				const auto opcode = bytes[i];
				if (opcode != kCallOpcode && opcode != kJumpOpcode) {
					continue;
				}
				std::int32_t rel = 0;
				std::memcpy(&rel, &bytes[i + 1], sizeof(rel));
				const auto site = text.address() + i;
				if (site + kRel32Size + static_cast<std::intptr_t>(rel) != a_target) {
					continue;
				}
				if (opcode == kJumpOpcode) {
					++sites.jumps;
					continue;
				}
				sites.calls.push_back(site);
			}

			return sites;
		}

		double Ms(std::int64_t a_nanoseconds)
		{
			return static_cast<double>(a_nanoseconds) / 1'000'000.0;
		}

		std::string EntryPointLabel(std::uint64_t a_key)
		{
			const auto  entryPoint = static_cast<RE::BGSEntryPoint::ENTRY_POINT>(a_key >> 32U);
			const auto  owner = static_cast<RE::FormID>(a_key & 0xFFFFFFFF);
			const auto* info = RE::BGSEntryPoint::GetEntryPoint(entryPoint);
			const auto  name = info && info->name ? std::string_view(info->name) : std::string_view("?");

			return std::format("{}({}) owner {:08X}", name, std::to_underlying(entryPoint), owner);
		}

		std::string PerkLabel(std::uint64_t a_key)
		{
			const auto  formID = static_cast<RE::FormID>(a_key);
			const auto* perk = RE::TESForm::LookupByID<RE::BGSPerk>(formID);
			if (!perk) {
				return std::format("{:08X}", formID);
			}
			const auto* file = perk->GetFile(0);

			return std::format("{:08X} \"{}\" {}", formID, perk->GetName(), file ? file->GetFilename() : std::string_view("?"));
		}

		template <class Label>
		void LogTally(std::string_view a_title, const PerkTally& a_tally, Label a_label)
		{
			const auto total = a_tally.Total();
			logger::debug("I5 perkprobe {}: {}x {:.1f} ms total", a_title, total.count, Ms(total.ns));
			for (const auto& row : a_tally.Top(kTopRows)) {
				logger::debug("I5 perkprobe   {:.1f} ms {}x {:.1f} us/call {}", Ms(row.ns), row.count,
					static_cast<double>(row.ns) / 1000.0 / row.count, a_label(row.key));
			}
		}
	}

	void Install()
	{
		const REL::Relocation<std::uintptr_t> target{ RELOCATION_ID(23073, 23526) };
		const auto                            sites = FindSites(target.address());
		auto&                                 trampoline = SKSE::GetTrampoline();
		for (const auto site : sites.calls) {
			Original() = trampoline.write_call<5>(site, HandleEntryPoint);
		}
		logger::info("PerkEntryProbe: hooked {} call sites, left {} tail jumps unhooked", sites.calls.size(), sites.jumps);

		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_BGSEntryPointPerkEntry[0] };
		if (!vtbl.address()) {
			logger::warn("PerkEntryProbe: perk entry vtable not found, condition checks not hooked");

			return;
		}
		OriginalCheck() = vtbl.write_vfunc(0x0, CheckConditionFilters);
		logger::info("PerkEntryProbe: hooked perk entry condition checks");
	}

	void LogBurst()
	{
		auto& s = State();
		if (s.entryPoints.Empty() && s.perks.Empty()) {
			return;
		}
		LogTally("entry points", s.entryPoints, EntryPointLabel);
		LogTally("perk conditions", s.perks, PerkLabel);
		ClearTallies();
	}

	void ClearTallies()
	{
		auto& s = State();
		s.entryPoints.Clear();
		s.perks.Clear();
	}

	std::int64_t CountedNs()
	{
		return Counted();
	}

	RequestScope::RequestScope()
	{
		++RequestDepth();
	}

	RequestScope::~RequestScope()
	{
		--RequestDepth();
	}
}
