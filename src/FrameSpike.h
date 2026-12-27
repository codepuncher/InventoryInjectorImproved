#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace InventoryInjectorImproved
{
	/**
	 * Fixed-capacity ring of recent frame durations (ms). Snapshot is oldest-to-newest.
	 */
	class FrameRing
	{
	public:
		explicit FrameRing(std::size_t a_cap) :
			_buf(a_cap == 0 ? 1 : a_cap)
		{}

		void Push(double a_ms)
		{
			_buf[_head] = a_ms;
			_head = (_head + 1) % _buf.size();
			if (_count < _buf.size()) {
				++_count;
			}
		}

		void Clear()
		{
			_head = 0;
			_count = 0;
		}

		[[nodiscard]] std::size_t Size() const { return _count; }

		[[nodiscard]] std::vector<double> Snapshot() const
		{
			std::vector<double> out;
			out.reserve(_count);
			const std::size_t start = (_head + _buf.size() - _count) % _buf.size();
			for (std::size_t i = 0; i < _count; ++i) {
				out.push_back(_buf[(start + i) % _buf.size()]);
			}
			return out;
		}

	private:
		std::vector<double> _buf;
		std::size_t         _head{ 0 };
		std::size_t         _count{ 0 };
	};

	enum class Bucket : std::uint8_t
	{
		Outside,
		Message,
		Advance,
		Display,
		Create,
	};

	inline constexpr std::size_t kBucketCount = 5;

	struct TimedCalls
	{
		std::array<std::uint32_t, kBucketCount> count{};
		std::array<double, kBucketCount>        ms{};

		void Add(Bucket a_bucket, double a_ms)
		{
			const auto i = static_cast<std::size_t>(a_bucket);
			count[i] += 1;
			ms[i] += a_ms;
		}

		void Add(const TimedCalls& a_other)
		{
			for (std::size_t i = 0; i < kBucketCount; ++i) {
				count[i] += a_other.count[i];
				ms[i] += a_other.ms[i];
			}
		}

		[[nodiscard]] std::uint32_t TotalCount() const
		{
			std::uint32_t total = 0;
			for (const auto c : count) {
				total += c;
			}

			return total;
		}

		[[nodiscard]] double TotalMs() const
		{
			double total = 0.0;
			for (const auto m : ms) {
				total += m;
			}

			return total;
		}
	};

	enum class ListStep : std::uint8_t
	{
		InvalidateData,
		Proc0,
		Proc1,
		Proc2,
		Proc3,
		RequestItemInfo,
		ItemInfoCallback,
		PerkEntry,
		ProcessEntry,
		UpdateList,
		SubUserEvent,
		CraftConfirm,
		SubList,
		SubItemCard,
	};

	inline constexpr std::size_t kListStepCount = static_cast<std::size_t>(ListStep::SubItemCard) + 1;
	inline constexpr std::size_t kListProcSteps = 4;

	inline constexpr std::array<std::string_view, kListStepCount> kListStepNames{ "inv", "p0", "p1", "p2", "p3", "rq", "cb", "perk", "pe", "upd", "sev", "ccb", "slist", "scard" };

	class BucketClock
	{
	public:
		static constexpr std::size_t kMaxDepth = 8;

		void Enter(Bucket a_bucket, double a_nowMs)
		{
			if (_depth == kMaxDepth) {
				++_overflow;

				return;
			}
			CreditTop(a_nowMs);
			_stack[_depth] = a_bucket;
			++_depth;
		}

		void Exit(double a_nowMs) noexcept
		{
			if (_overflow > 0) {
				--_overflow;

				return;
			}
			if (_depth == 0) {
				return;
			}
			CreditTop(a_nowMs);
			--_depth;
		}

		[[nodiscard]] Bucket Current() const { return _depth == 0 ? Bucket::Outside : _stack[_depth - 1]; }

		[[nodiscard]] std::array<double, kBucketCount> TakeTotals()
		{
			const auto out = _totals;
			_totals = {};

			return out;
		}

	private:
		void CreditTop(double a_nowMs) noexcept
		{
			if (_depth > 0) {
				_totals[static_cast<std::size_t>(_stack[_depth - 1])] += a_nowMs - _lastMs;
			}
			_lastMs = a_nowMs;
		}

		std::array<Bucket, kMaxDepth>    _stack{};
		std::array<double, kBucketCount> _totals{};
		std::size_t                      _depth{ 0 };
		std::size_t                      _overflow{ 0 };
		double                           _lastMs{ 0.0 };
	};

	struct FrameRecord
	{
		double                                  frameMs{ 0.0 };
		std::array<double, kBucketCount>        bucketMs{};
		TimedCalls                              invld;
		TimedCalls                              plist;
		double                                  plistI4Ms{ 0.0 };
		std::array<std::uint32_t, kBucketCount> offThread{};
		std::array<TimedCalls, kListStepCount>  steps{};

		void Add(const FrameRecord& a_other)
		{
			frameMs += a_other.frameMs;
			for (std::size_t i = 0; i < kBucketCount; ++i) {
				bucketMs[i] += a_other.bucketMs[i];
				offThread[i] += a_other.offThread[i];
			}
			invld.Add(a_other.invld);
			plist.Add(a_other.plist);
			plistI4Ms += a_other.plistI4Ms;
			for (std::size_t i = 0; i < kListStepCount; ++i) {
				steps[i].Add(a_other.steps[i]);
			}
		}
	};

	[[nodiscard]] inline double OutsideMs(const FrameRecord& a_frame)
	{
		const double inMenu = a_frame.bucketMs[static_cast<std::size_t>(Bucket::Message)] +
		                      a_frame.bucketMs[static_cast<std::size_t>(Bucket::Advance)] +
		                      a_frame.bucketMs[static_cast<std::size_t>(Bucket::Display)];

		return (std::max)(0.0, a_frame.frameMs - inMenu);
	}

	[[nodiscard]] inline std::optional<double> MedianFrameMs(std::span<const double> a_frames)
	{
		constexpr std::size_t kMinFrames = 8;
		if (a_frames.size() < kMinFrames) {
			return std::nullopt;
		}
		std::vector<double> sorted(a_frames.begin(), a_frames.end());
		std::ranges::sort(sorted);
		const std::size_t mid = sorted.size() / 2;

		return sorted.size() % 2 == 0 ? (sorted[mid - 1] + sorted[mid]) / 2.0 : sorted[mid];
	}

	struct BurstSummary
	{
		std::string           menu;
		std::uint32_t         count{ 0 };
		std::uint32_t         refreshes{ 0 };
		std::uint32_t         frames{ 0 };
		std::optional<double> baselineMs;
		double                avgFrameMs{ 0.0 };
		FrameRecord           totals;
		FrameRecord           peak;
	};

	class BurstTracker
	{
	public:
		static constexpr std::uint32_t kQuietFrames = 4;
		static constexpr std::uint32_t kMaxFrames = 600;
		static constexpr std::size_t   kBaselineReuseFrames = 16;

		std::optional<BurstSummary> OnRefresh(std::string_view a_menu, std::uint32_t a_count, std::span<const double> a_preFrames)
		{
			std::optional<BurstSummary> closed;
			if (_open && _open->menu != a_menu) {
				closed = Close();
			}
			if (!_open) {
				const bool reuse = _lastBaseline && _lastMenu == a_menu && _framesSinceClose < kBaselineReuseFrames;
				_open.emplace();
				_open->menu = a_menu;
				_open->baselineMs = reuse ? _lastBaseline : MedianFrameMs(a_preFrames);
			}
			_open->count = a_count;
			++_open->refreshes;
			_refreshedSinceFrame = true;

			return closed;
		}

		std::optional<BurstSummary> OnFrame(const FrameRecord& a_frame)
		{
			if (!_open) {
				_framesSinceClose = (std::min)(_framesSinceClose + 1, kBaselineReuseFrames);

				return std::nullopt;
			}
			++_open->frames;
			_open->totals.Add(a_frame);
			if (a_frame.frameMs > _open->peak.frameMs) {
				_open->peak = a_frame;
			}
			_quiet = _refreshedSinceFrame ? 0 : _quiet + 1;
			_refreshedSinceFrame = false;
			if (_quiet < kQuietFrames && _open->frames < kMaxFrames) {
				return std::nullopt;
			}

			return Close();
		}

		void Reset()
		{
			ClearOpen();
			_lastBaseline.reset();
			_lastMenu.clear();
			_framesSinceClose = kBaselineReuseFrames;
		}

		[[nodiscard]] bool IsOpen() const { return _open.has_value(); }

	private:
		BurstSummary Close()
		{
			BurstSummary out = std::move(*_open);
			out.avgFrameMs = out.frames == 0 ? 0.0 : out.totals.frameMs / out.frames;
			ClearOpen();
			_lastBaseline = out.baselineMs;
			_lastMenu = out.menu;
			_framesSinceClose = 0;

			return out;
		}

		void ClearOpen()
		{
			_open.reset();
			_refreshedSinceFrame = false;
			_quiet = 0;
		}

		std::optional<BurstSummary> _open;
		bool                        _refreshedSinceFrame{ false };
		std::uint32_t               _quiet{ 0 };
		std::optional<double>       _lastBaseline;
		std::string                 _lastMenu;
		std::size_t                 _framesSinceClose{ kBaselineReuseFrames };
	};

	[[nodiscard]] inline std::string FormatListSteps(const std::array<TimedCalls, kListStepCount>& a_steps)
	{
		if (std::ranges::none_of(a_steps, [](const TimedCalls& a_step) { return a_step.TotalCount() != 0; })) {
			return {};
		}
		std::string out = " | list";
		for (std::size_t i = 0; i < kListStepCount; ++i) {
			if (a_steps[i].TotalCount() != 0) {
				out += std::format(" {} {}x {:.1f}", kListStepNames[i], a_steps[i].TotalCount(), a_steps[i].TotalMs());
			}
		}

		return out + " ms";
	}

	[[nodiscard]] inline std::string FormatBurst(const BurstSummary& a_s)
	{
		const auto at = [](const auto& a_array, Bucket a_bucket) { return a_array[static_cast<std::size_t>(a_bucket)]; };
		const auto counts = [&](const std::array<std::uint32_t, kBucketCount>& a_count) {
			return std::format("msg {} adv {} disp {} out {}", at(a_count, Bucket::Message), at(a_count, Bucket::Advance),
				at(a_count, Bucket::Display), at(a_count, Bucket::Outside));
		};
		const auto   calls = [&](const TimedCalls& a_calls) { return counts(a_calls.count); };
		const double frames = a_s.frames == 0 ? 1.0 : static_cast<double>(a_s.frames);
		const auto   perCall = [](double a_ms, std::uint32_t a_count) { return a_count == 0 ? 0.0 : a_ms / a_count; };
		const auto   base = a_s.baselineMs ? std::format("{:.1f}", *a_s.baselineMs) : std::string("n/a");
		const auto&  t = a_s.totals;
		const auto&  p = a_s.peak;
		auto         line = std::format(
			"I5 frameprobe [{}] N={} refreshes={} frames={} | base {} avg {:.1f} peak {:.1f} ms"
			" | avg/frame msg {:.1f} adv {:.1f} disp {:.1f} out {:.1f}"
			" | invld {}x {:.1f}/call ({}) | plist {}x {:.1f}/call (i4 {:.1f}/call) ({})"
			" | peak frame msg {:.1f} adv {:.1f} disp {:.1f} out {:.1f}",
			a_s.menu, a_s.count, a_s.refreshes, a_s.frames, base, a_s.avgFrameMs, p.frameMs,
			at(t.bucketMs, Bucket::Message) / frames, at(t.bucketMs, Bucket::Advance) / frames,
			at(t.bucketMs, Bucket::Display) / frames, OutsideMs(t) / frames,
			t.invld.TotalCount(), perCall(t.invld.TotalMs(), t.invld.TotalCount()), calls(t.invld),
			t.plist.TotalCount(), perCall(t.plist.TotalMs(), t.plist.TotalCount()), perCall(t.plistI4Ms, t.plist.TotalCount()), calls(t.plist),
			at(p.bucketMs, Bucket::Message), at(p.bucketMs, Bucket::Advance), at(p.bucketMs, Bucket::Display), OutsideMs(p));
		line += FormatListSteps(t.steps);
		if (std::ranges::any_of(t.offThread, [](std::uint32_t a_n) { return a_n != 0; })) {
			line += std::format(" | offthread {}", counts(t.offThread));
		}

		return line;
	}
}
