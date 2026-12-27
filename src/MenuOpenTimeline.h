#pragma once

#include "FrameSpike.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace InventoryInjectorImproved
{
	enum class MenuOpenEnd : std::uint8_t
	{
		Settled,
		Steady,
		Closed,
		Interrupted,
		TimedOut,
	};

	inline constexpr std::size_t kMaxSlowFrameLines = 20;

	struct MenuOpenFrame
	{
		double      startMs{ 0.0 };
		FrameRecord record;
	};

	struct OffThreadCall
	{
		Bucket bucket{ Bucket::Outside };
		double startMs{ 0.0 };
		double ms{ 0.0 };
	};

	struct MenuOpenSummary
	{
		static constexpr double kSlowFactor = 1.5;
		static constexpr double kFallbackBaselineMs = 1000.0 / 30.0;

		std::string                menu;
		std::uint32_t              openNumber{ 0 };
		std::optional<double>      baselineMs;
		std::optional<double>      openedAtMs;
		std::optional<double>      steadyMs;
		MenuOpenEnd                end{ MenuOpenEnd::Settled };
		std::vector<MenuOpenFrame> frames;
		std::vector<OffThreadCall> offThread;

		[[nodiscard]] bool IsSlow(const FrameRecord& a_frame) const { return a_frame.frameMs > kSlowFactor * baselineMs.value_or(kFallbackBaselineMs); }

		[[nodiscard]] std::size_t SlowFrames() const
		{
			return static_cast<std::size_t>(std::ranges::count_if(frames, [this](const MenuOpenFrame& a_frame) { return IsSlow(a_frame.record); }));
		}

		[[nodiscard]] double SlowMs() const
		{
			double total = 0.0;
			for (const auto& frame : frames) {
				total += IsSlow(frame.record) ? frame.record.frameMs : 0.0;
			}

			return total;
		}

		[[nodiscard]] double LongestMs() const
		{
			double longest = 0.0;
			for (const auto& frame : frames) {
				longest = (std::max)(longest, frame.record.frameMs);
			}

			return longest;
		}
	};

	/**
	 * Frame starts are relative to the menu's creation, so the frame containing it starts below zero.
	 */
	class MenuOpenTimeline
	{
	public:
		static constexpr std::uint32_t kQuietFrames = 4;
		static constexpr std::size_t   kSteadyFrames = 8;
		static constexpr double        kSteadyFactor = 1.25;
		static constexpr std::size_t   kMaxFrames = 600;
		static constexpr std::size_t   kMaxFramesAfterRefresh = 30;
		static constexpr double        kMinOffThreadMs = 1.0;

		[[nodiscard]] std::optional<MenuOpenSummary> Begin(std::string_view a_menu, double a_nowMs, std::optional<double> a_baselineMs)
		{
			auto interrupted = _open ? std::optional(Finish(_closed ? MenuOpenEnd::Closed : MenuOpenEnd::Interrupted)) : std::nullopt;
			_requestMs = a_nowMs;
			_open.emplace();
			_open->menu = a_menu;
			_open->baselineMs = a_baselineMs;

			return interrupted;
		}

		void Opened(std::uint32_t a_openNumber, double a_nowMs)
		{
			if (!_open) {
				return;
			}
			_open->openNumber = a_openNumber;
			_open->openedAtMs = a_nowMs - _requestMs;
		}

		void NoteOffThread(Bucket a_bucket, double a_startMs, double a_ms)
		{
			if (!_open || a_ms < kMinOffThreadMs) {
				return;
			}
			_open->offThread.push_back({ .bucket = a_bucket, .startMs = a_startMs - _requestMs, .ms = a_ms });
		}

		void Closed(std::string_view a_menu) { _closed = _closed || IsTracking(a_menu); }

		[[nodiscard]] bool IsTracking(std::string_view a_menu) const { return _open && _open->menu == a_menu; }

		std::optional<MenuOpenSummary> OnFrame(const FrameRecord& a_frame, double a_nowMs)
		{
			if (!_open) {
				return std::nullopt;
			}
			_open->frames.push_back({ .startMs = a_nowMs - a_frame.frameMs - _requestMs, .record = a_frame });
			const bool refreshed = a_frame.steps.at(static_cast<std::size_t>(ListStep::Proc0)).TotalCount() > 0;
			_refreshed = _refreshed || refreshed;
			_sinceRefresh = refreshed ? 0 : _sinceRefresh + 1;
			_quiet = refreshed || _open->IsSlow(a_frame) ? 0 : _quiet + 1;
			if (_closed) {
				return Finish(MenuOpenEnd::Closed);
			}
			if (_refreshed && _quiet >= kQuietFrames) {
				return Finish(MenuOpenEnd::Settled);
			}
			if (_refreshed && IsSteady()) {
				_open->steadyMs = RecentMs() / static_cast<double>(kSteadyFrames);
				_open->frames.resize(_open->frames.size() - kSteadyFrames);

				return Finish(MenuOpenEnd::Steady);
			}
			if (_open->frames.size() >= kMaxFrames || (_refreshed && _sinceRefresh >= kMaxFramesAfterRefresh)) {
				return Finish(MenuOpenEnd::TimedOut);
			}

			return std::nullopt;
		}

		void Reset()
		{
			_open.reset();
			_refreshed = false;
			_closed = false;
			_quiet = 0;
			_sinceRefresh = 0;
		}

	private:
		[[nodiscard]] bool IsSteady() const
		{
			if (_sinceRefresh < kSteadyFrames) {
				return false;
			}
			const auto recent = std::span(_open->frames).last(kSteadyFrames);
			const auto [fastest, slowest] = std::ranges::minmax(recent | std::views::transform([](const MenuOpenFrame& a_frame) { return a_frame.record.frameMs; }));

			return slowest <= kSteadyFactor * fastest;
		}

		[[nodiscard]] double RecentMs() const
		{
			double total = 0.0;
			for (const auto& frame : std::span(_open->frames).last(kSteadyFrames)) {
				total += frame.record.frameMs;
			}

			return total;
		}

		MenuOpenSummary Finish(MenuOpenEnd a_end)
		{
			MenuOpenSummary out = std::move(*_open);
			out.end = a_end;
			Reset();

			return out;
		}

		std::optional<MenuOpenSummary> _open;
		double                         _requestMs{ 0.0 };
		std::uint32_t                  _quiet{ 0 };
		std::size_t                    _sinceRefresh{ 0 };
		bool                           _refreshed{ false };
		bool                           _closed{ false };
	};

	[[nodiscard]] inline double UnexplainedMs(const FrameRecord& a_frame)
	{
		constexpr auto kOutside = static_cast<std::size_t>(Bucket::Outside);
		const double   listMs = (std::max)(a_frame.steps.at(static_cast<std::size_t>(ListStep::InvalidateData)).ms.at(kOutside), a_frame.invld.ms.at(kOutside));
		const double   createMs = a_frame.bucketMs.at(static_cast<std::size_t>(Bucket::Create));

		return (std::max)(0.0, OutsideMs(a_frame) - createMs - listMs);
	}

	[[nodiscard]] inline std::string_view MenuOpenEndName(MenuOpenEnd a_end)
	{
		switch (a_end) {
		case MenuOpenEnd::Settled:
			return "settled";
		case MenuOpenEnd::Steady:
			return "steady";
		case MenuOpenEnd::Closed:
			return "closed";
		case MenuOpenEnd::Interrupted:
			return "interrupted";
		case MenuOpenEnd::TimedOut:
			return "timed out";
		}

		return "?";
	}

	[[nodiscard]] inline std::string FormatOffThread(const std::vector<OffThreadCall>& a_calls)
	{
		std::string out = "I5 menuopen   off thread:";
		for (std::size_t i = 0; i < a_calls.size(); ++i) {
			const auto& call = a_calls[i];
			out += std::format("{} {} {:.1f} ms at {:+.1f}", i == 0 ? "" : ",", call.bucket == Bucket::Create ? "create" : "msg", call.ms, call.startMs);
		}

		return out;
	}

	[[nodiscard]] inline std::vector<std::size_t> LongestSlowFrames(const MenuOpenSummary& a_summary)
	{
		std::vector<std::size_t> slow;
		for (std::size_t i = 0; i < a_summary.frames.size(); ++i) {
			if (a_summary.IsSlow(a_summary.frames[i].record)) {
				slow.push_back(i);
			}
		}
		std::ranges::stable_sort(slow, std::ranges::greater{}, [&](std::size_t a_index) { return a_summary.frames[a_index].record.frameMs; });
		slow.resize((std::min)(slow.size(), kMaxSlowFrameLines));
		std::ranges::sort(slow);

		return slow;
	}

	[[nodiscard]] inline std::vector<std::string> FormatMenuOpen(const MenuOpenSummary& a_summary)
	{
		const auto               at = [](const FrameRecord& a_frame, Bucket a_bucket) { return a_frame.bucketMs.at(static_cast<std::size_t>(a_bucket)); };
		std::vector<std::string> lines;
		const auto               opened = a_summary.openNumber == 0 ? std::string("never opened") : std::format("open {} since launch", a_summary.openNumber);
		const auto               base = a_summary.baselineMs ? std::format("{:.1f}", *a_summary.baselineMs) : std::string("n/a");
		const auto               openedAt = a_summary.openedAtMs ? std::format(" | opened at {:+.1f}", *a_summary.openedAtMs) : std::string();
		const auto               steady = a_summary.steadyMs ? std::format(" at {:.1f} for {} frames", *a_summary.steadyMs, MenuOpenTimeline::kSteadyFrames) : std::string();
		const auto               slowFrames = a_summary.SlowFrames();
		lines.push_back(std::format("I5 menuopen [{}] {} | {} slow of {} frames, {:.1f} ms, longest {:.1f} | base {}{} | {}{}",
			a_summary.menu, opened, slowFrames, a_summary.frames.size(), a_summary.SlowMs(), a_summary.LongestMs(), base, openedAt,
			MenuOpenEndName(a_summary.end), steady));
		for (const auto i : LongestSlowFrames(a_summary)) {
			const auto& [startMs, frame] = a_summary.frames[i];
			lines.push_back(std::format("I5 menuopen   frame {} at {:+.1f}: {:.1f} ms | create {:.1f} msg {:.1f} adv {:.1f} disp {:.1f} | unexplained {:.1f}{}",
				i + 1, startMs, frame.frameMs, at(frame, Bucket::Create), at(frame, Bucket::Message), at(frame, Bucket::Advance), at(frame, Bucket::Display),
				UnexplainedMs(frame), FormatListSteps(frame.steps)));
		}
		if (slowFrames > kMaxSlowFrameLines) {
			lines.push_back(std::format("I5 menuopen   {} shorter slow frames not shown", slowFrames - kMaxSlowFrameLines));
		}
		if (!a_summary.offThread.empty()) {
			lines.push_back(FormatOffThread(a_summary.offThread));
		}

		return lines;
	}
}
