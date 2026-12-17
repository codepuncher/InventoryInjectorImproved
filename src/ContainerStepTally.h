#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

namespace InventoryInjectorImproved
{
	enum class ContainerStep : std::uint8_t
	{
		Rebuild,
		Partial,
		Fill,
		Refs,
		Sort,
		Enabled,
		Mark,
		BestInClass,
		BestInClassFinish,
		Select,
		Invalidate,
	};

	inline constexpr std::size_t kContainerStepCount = 11;

	class ContainerStepTally
	{
	public:
		void Add(ContainerStep a_step, std::int64_t a_nanoseconds, std::int64_t a_perkNanoseconds)
		{
			auto& row = _rows[Index(a_step)];
			row.count += 1;
			row.ns += a_nanoseconds;
			row.perkNs += a_perkNanoseconds;
		}

		[[nodiscard]] std::uint32_t Count(ContainerStep a_step) const { return _rows[Index(a_step)].count; }

		[[nodiscard]] std::int64_t Ns(ContainerStep a_step) const { return _rows[Index(a_step)].ns; }

		[[nodiscard]] std::int64_t PerkNs(ContainerStep a_step) const { return _rows[Index(a_step)].perkNs; }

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
			std::int64_t  perkNs{ 0 };
		};

		static constexpr std::size_t Index(ContainerStep a_step) { return static_cast<std::size_t>(a_step); }

		std::array<Row, kContainerStepCount> _rows{};
	};

	[[nodiscard]] inline std::string FormatContainerLine(const ContainerStepTally& a_tally)
	{
		const auto ms = [](std::int64_t a_ns) { return static_cast<double>(std::max<std::int64_t>(a_ns, 0)) / 1'000'000.0; };
		const auto step = [&](std::string_view a_name, ContainerStep a_step) {
			return std::format("{} {}x {:.1f} (perk {:.1f})", a_name, a_tally.Count(a_step), ms(a_tally.Ns(a_step)),
				ms(a_tally.PerkNs(a_step)));
		};
		constexpr std::array kInner{
			ContainerStep::Partial,
			ContainerStep::Fill,
			ContainerStep::Refs,
			ContainerStep::Sort,
			ContainerStep::Enabled,
			ContainerStep::Mark,
			ContainerStep::BestInClass,
			ContainerStep::BestInClassFinish,
			ContainerStep::Select,
			ContainerStep::Invalidate,
		};
		std::int64_t inner = 0;
		std::int64_t innerPerk = 0;
		for (const auto s : kInner) {
			inner += a_tally.Ns(s);
			innerPerk += a_tally.PerkNs(s);
		}
		const auto rebuild = ContainerStep::Rebuild;

		return std::format("I5 containerprobe: {} | {} | {} | {} | {} | {} | {} | {} | {} | {} | {} | rest {:.1f} (perk {:.1f})",
			step("rebuild", rebuild), step("partial", ContainerStep::Partial), step("fill", ContainerStep::Fill),
			step("refs", ContainerStep::Refs), step("sort", ContainerStep::Sort), step("enabled", ContainerStep::Enabled),
			step("mark", ContainerStep::Mark), step("bic", ContainerStep::BestInClass),
			step("bicfinish", ContainerStep::BestInClassFinish), step("select", ContainerStep::Select),
			step("invld", ContainerStep::Invalidate), ms(a_tally.Ns(rebuild) - inner), ms(a_tally.PerkNs(rebuild) - innerPerk));
	}
}
