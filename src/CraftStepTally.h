#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>

namespace InventoryInjectorImproved
{
	enum class CraftStep : std::uint8_t
	{
		Consume,
		Notify,
		Xp,
		Story,
		Crafted,
		Rebuild,
		Sound,
		Condition,
		Invalidate,
		Clear,
		Append,
		Sort,
		KeywordForm,
		MapCopy,
		MapLookup,
		MapDestroy,
		Populate,
		GetMember,
		Finish,
		ListGet,
		ListResize,
		Name,
		SetMember,
		PushBack,
		Release,
	};

	inline constexpr std::size_t kCraftStepCount = 25;

	class CraftStepTally
	{
	public:
		void Add(CraftStep a_step, std::int64_t a_nanoseconds)
		{
			auto& row = _rows[Index(a_step)];
			row.count += 1;
			row.ns += a_nanoseconds;
		}

		[[nodiscard]] std::uint32_t Count(CraftStep a_step) const { return _rows[Index(a_step)].count; }

		[[nodiscard]] std::int64_t Ns(CraftStep a_step) const { return _rows[Index(a_step)].ns; }

		[[nodiscard]] bool Empty() const
		{
			return std::ranges::all_of(_rows, [](const Row& a_row) { return a_row.count == 0; });
		}

		void Clear() { _rows = {}; }

	private:
		struct Row
		{
			std::uint32_t count{ 0 };
			std::int64_t  ns{ 0 };
		};

		static constexpr std::size_t Index(CraftStep a_step) { return static_cast<std::size_t>(a_step); }

		std::array<Row, kCraftStepCount> _rows{};
	};

	[[nodiscard]] inline std::string FormatCraftLine(const CraftStepTally& a_tally, std::int64_t a_confirmNs)
	{
		const auto ms = [](std::int64_t a_ns) { return static_cast<double>(std::max<std::int64_t>(a_ns, 0)) / 1'000'000.0; };
		const auto ns = [&](CraftStep a_step) { return a_tally.Ns(a_step); };
		const auto count = [&](CraftStep a_step) { return a_tally.Count(a_step); };
		const auto rebuild = ns(CraftStep::Rebuild);
		const auto populate = ns(CraftStep::Populate);
		const auto populateParts = ns(CraftStep::ListGet) + ns(CraftStep::ListResize) + ns(CraftStep::Name) +
		                           ns(CraftStep::SetMember) + ns(CraftStep::PushBack) + ns(CraftStep::Release);
		const auto phases = ns(CraftStep::Clear) + ns(CraftStep::Condition) + ns(CraftStep::Append) + ns(CraftStep::Sort) +
		                    ns(CraftStep::KeywordForm) + ns(CraftStep::MapCopy) + ns(CraftStep::MapLookup) +
		                    ns(CraftStep::MapDestroy) + populate + ns(CraftStep::GetMember) +
		                    ns(CraftStep::Invalidate) + ns(CraftStep::Finish);
		const auto steps = ns(CraftStep::Consume) + ns(CraftStep::Notify) + ns(CraftStep::Xp) + ns(CraftStep::Story) +
		                   ns(CraftStep::Crafted) + rebuild + ns(CraftStep::Sound);

		return std::format(
			"I5 craftprobe: confirm {:.1f} ms | consume {:.1f} | notify {:.1f} | xp {:.1f} | story {:.1f} | crafted {:.1f} | "
			"rebuild {:.1f} (clear {:.1f}, cond {}x {:.1f}, append {}x {:.1f}, sort {:.1f}, kwform {}x {:.1f}, "
			"mapcopy {}x {:.1f}, lookup {}x {:.1f}, mapfree {}x {:.1f}, populate {:.1f} (getlist {:.1f}, resize {:.1f}, "
			"name {}x {:.1f}, setmember {}x {:.1f}, pushback {}x {:.1f}, release {}x {:.1f}, create+rest {:.1f}), "
			"getmember {:.1f}, invld {:.1f}, finish {:.1f}, rest {:.1f}) | sound {:.1f} | remainder {:.1f}",
			ms(a_confirmNs), ms(ns(CraftStep::Consume)), ms(ns(CraftStep::Notify)), ms(ns(CraftStep::Xp)),
			ms(ns(CraftStep::Story)), ms(ns(CraftStep::Crafted)), ms(rebuild), ms(ns(CraftStep::Clear)),
			count(CraftStep::Condition), ms(ns(CraftStep::Condition)), count(CraftStep::Append), ms(ns(CraftStep::Append)),
			ms(ns(CraftStep::Sort)), count(CraftStep::KeywordForm), ms(ns(CraftStep::KeywordForm)), count(CraftStep::MapCopy),
			ms(ns(CraftStep::MapCopy)), count(CraftStep::MapLookup), ms(ns(CraftStep::MapLookup)), count(CraftStep::MapDestroy),
			ms(ns(CraftStep::MapDestroy)), ms(populate), ms(ns(CraftStep::ListGet)), ms(ns(CraftStep::ListResize)),
			count(CraftStep::Name), ms(ns(CraftStep::Name)), count(CraftStep::SetMember), ms(ns(CraftStep::SetMember)),
			count(CraftStep::PushBack), ms(ns(CraftStep::PushBack)), count(CraftStep::Release), ms(ns(CraftStep::Release)),
			ms(populate - populateParts), ms(ns(CraftStep::GetMember)),
			ms(ns(CraftStep::Invalidate)), ms(ns(CraftStep::Finish)), ms(rebuild - phases), ms(ns(CraftStep::Sound)),
			ms(a_confirmNs - steps));
	}

	[[nodiscard]] inline std::optional<std::uintptr_t> DecodeCallTarget(std::span<const std::uint8_t, 5> a_bytes, std::uintptr_t a_site)
	{
		constexpr std::uint8_t kCallOpcode = 0xE8;
		if (a_bytes[0] != kCallOpcode) {
			return std::nullopt;
		}
		const std::array<std::uint8_t, 4> raw{ a_bytes[1], a_bytes[2], a_bytes[3], a_bytes[4] };
		const auto                        rel = std::bit_cast<std::int32_t>(raw);

		return a_site + a_bytes.size() + static_cast<std::intptr_t>(rel);
	}
}
