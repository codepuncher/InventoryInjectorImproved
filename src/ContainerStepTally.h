#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>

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
		Remove,
		Actor,
		AddPlayer,
		AddOwner,
		Collect,
		Filter,
		Create,
		SetData,
		Entry,
	};

	inline constexpr std::size_t kContainerStepCount = 20;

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

	namespace ContainerFormat
	{
		[[nodiscard]] inline double Ms(std::int64_t a_ns) { return static_cast<double>(std::max<std::int64_t>(a_ns, 0)) / 1'000'000.0; }

		[[nodiscard]] inline std::string Step(const ContainerStepTally& a_tally, std::string_view a_name, ContainerStep a_step)
		{
			return std::format("{} {}x {:.1f} (perk {:.1f})", a_name, a_tally.Count(a_step), Ms(a_tally.Ns(a_step)), Ms(a_tally.PerkNs(a_step)));
		}

		[[nodiscard]] inline std::string Rest(const ContainerStepTally& a_tally, std::span<const ContainerStep> a_outer,
			std::span<const ContainerStep> a_inner)
		{
			std::int64_t ns = 0;
			std::int64_t perkNs = 0;
			for (const auto s : a_outer) {
				ns += a_tally.Ns(s);
				perkNs += a_tally.PerkNs(s);
			}
			for (const auto s : a_inner) {
				ns -= a_tally.Ns(s);
				perkNs -= a_tally.PerkNs(s);
			}

			return std::format("rest {:.1f} (perk {:.1f})", Ms(ns), Ms(perkNs));
		}
	}

	[[nodiscard]] inline std::string FormatContainerLine(const ContainerStepTally& a_tally)
	{
		using ContainerFormat::Step;
		constexpr std::array kOuter{ ContainerStep::Rebuild };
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

		return std::format("I5 containerprobe: {} | {} | {} | {} | {} | {} | {} | {} | {} | {} | {} | {}",
			Step(a_tally, "rebuild", ContainerStep::Rebuild), Step(a_tally, "partial", ContainerStep::Partial),
			Step(a_tally, "fill", ContainerStep::Fill), Step(a_tally, "refs", ContainerStep::Refs), Step(a_tally, "sort", ContainerStep::Sort),
			Step(a_tally, "enabled", ContainerStep::Enabled), Step(a_tally, "mark", ContainerStep::Mark),
			Step(a_tally, "bic", ContainerStep::BestInClass), Step(a_tally, "bicfinish", ContainerStep::BestInClassFinish),
			Step(a_tally, "select", ContainerStep::Select), Step(a_tally, "invld", ContainerStep::Invalidate),
			ContainerFormat::Rest(a_tally, kOuter, kInner));
	}

	[[nodiscard]] inline std::string FormatBarterLine(const ContainerStepTally& a_tally)
	{
		using ContainerFormat::Step;
		constexpr std::array kOuter{ ContainerStep::Rebuild };
		constexpr std::array kInner{
			ContainerStep::Partial,
			ContainerStep::Fill,
			ContainerStep::BestInClass,
			ContainerStep::BestInClassFinish,
			ContainerStep::Select,
		};

		return std::format("I5 barterprobe: {} | {} | {} | {} | {} | {} | {}", Step(a_tally, "rebuild", ContainerStep::Rebuild),
			Step(a_tally, "partial", ContainerStep::Partial), Step(a_tally, "fill", ContainerStep::Fill),
			Step(a_tally, "bic", ContainerStep::BestInClass), Step(a_tally, "bicfinish", ContainerStep::BestInClassFinish),
			Step(a_tally, "select", ContainerStep::Select), ContainerFormat::Rest(a_tally, kOuter, kInner));
	}

	[[nodiscard]] inline std::string FormatBarterFillLine(const ContainerStepTally& a_tally)
	{
		using ContainerFormat::Step;
		constexpr std::array kFill{ ContainerStep::Fill };
		constexpr std::array kAdds{ ContainerStep::AddPlayer, ContainerStep::AddOwner };
		constexpr std::array kAddSteps{
			ContainerStep::Entry,
			ContainerStep::Filter,
			ContainerStep::Create,
			ContainerStep::SetData,
		};

		return std::format("I5 barterprobe fill: {} | {} | {} || add: {} | {} | {} | {} | {}", Step(a_tally, "addplayer", ContainerStep::AddPlayer),
			Step(a_tally, "addvendor", ContainerStep::AddOwner), ContainerFormat::Rest(a_tally, kFill, kAdds),
			Step(a_tally, "entry", ContainerStep::Entry), Step(a_tally, "filter", ContainerStep::Filter),
			Step(a_tally, "create", ContainerStep::Create), Step(a_tally, "set", ContainerStep::SetData),
			ContainerFormat::Rest(a_tally, kAdds, kAddSteps));
	}

	[[nodiscard]] inline std::string FormatPartialLine(const ContainerStepTally& a_tally)
	{
		using ContainerFormat::Step;
		constexpr std::array kPartial{ ContainerStep::Partial };
		constexpr std::array kPartialSteps{
			ContainerStep::Remove,
			ContainerStep::Actor,
			ContainerStep::AddPlayer,
			ContainerStep::AddOwner,
		};
		constexpr std::array kAdds{ ContainerStep::AddPlayer, ContainerStep::AddOwner };
		constexpr std::array kAddSteps{
			ContainerStep::Collect,
			ContainerStep::Filter,
			ContainerStep::Create,
			ContainerStep::SetData,
		};

		return std::format("I5 containerprobe partial: {} | {} | {} | {} | {} || add: {} | {} | {} | {} | {}",
			Step(a_tally, "remove", ContainerStep::Remove), Step(a_tally, "actor", ContainerStep::Actor),
			Step(a_tally, "addplayer", ContainerStep::AddPlayer), Step(a_tally, "addowner", ContainerStep::AddOwner),
			ContainerFormat::Rest(a_tally, kPartial, kPartialSteps), Step(a_tally, "collect", ContainerStep::Collect),
			Step(a_tally, "filter", ContainerStep::Filter), Step(a_tally, "create", ContainerStep::Create),
			Step(a_tally, "set", ContainerStep::SetData), ContainerFormat::Rest(a_tally, kAdds, kAddSteps));
	}
}
