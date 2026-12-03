#include "PCH.h"

#include "PerkEntryProbe.h"

#include "FrameProbe.h"

#include <cstring>
#include <span>
#include <vector>

namespace InventoryInjectorImproved::PerkEntryProbe
{
	namespace
	{
		using Arg = std::uintptr_t;
		using HandleEntryPointFn = void(std::uint32_t, RE::Actor*, Arg, Arg, Arg, Arg, Arg, Arg, Arg, Arg);

		constexpr std::uint8_t kCallOpcode = 0xE8;
		constexpr std::uint8_t kJumpOpcode = 0xE9;
		constexpr std::size_t  kRel32Size = 5;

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
			if (RequestDepth() == 0 || PerkDepth() != 0 || !spdlog::should_log(spdlog::level::debug)) {
				Original()(a_entryPoint, a_owner, a_3, a_4, a_5, a_6, a_7, a_8, a_9, a_10);

				return;
			}
			++PerkDepth();
			const auto t0 = std::chrono::steady_clock::now();
			Original()(a_entryPoint, a_owner, a_3, a_4, a_5, a_6, a_7, a_8, a_9, a_10);
			const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count();
			--PerkDepth();
			FrameProbe::NoteListStep(ListStep::PerkEntry, ns);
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
