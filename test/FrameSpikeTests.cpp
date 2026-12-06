#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "FrameSpike.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using Catch::Matchers::WithinAbs;
using InventoryInjectorImproved::Bucket;
using InventoryInjectorImproved::BucketClock;
using InventoryInjectorImproved::BurstSummary;
using InventoryInjectorImproved::BurstTracker;
using InventoryInjectorImproved::FormatBurst;
using InventoryInjectorImproved::FrameRecord;
using InventoryInjectorImproved::FrameRing;
using InventoryInjectorImproved::ListStep;
using InventoryInjectorImproved::OutsideMs;

namespace
{
	constexpr auto kOutside = static_cast<std::size_t>(Bucket::Outside);
	constexpr auto kMessage = static_cast<std::size_t>(Bucket::Message);
	constexpr auto kAdvance = static_cast<std::size_t>(Bucket::Advance);
	constexpr auto kDisplay = static_cast<std::size_t>(Bucket::Display);
	constexpr auto kRequestItemInfo = static_cast<std::size_t>(ListStep::RequestItemInfo);

	FrameRecord Frame(double a_ms)
	{
		FrameRecord f;
		f.frameMs = a_ms;

		return f;
	}

	std::vector<double> Flat(std::size_t a_count, double a_ms)
	{
		return std::vector<double>(a_count, a_ms);
	}
}

TEST_CASE("FrameRing keeps last N in oldest-to-newest order", "[frameprobe]")
{
	FrameRing ring(3);
	ring.Push(1.0);
	ring.Push(2.0);
	CHECK(ring.Snapshot() == std::vector<double>{ 1.0, 2.0 });

	ring.Push(3.0);
	ring.Push(4.0);  // evicts 1.0
	CHECK(ring.Size() == 3);
	CHECK(ring.Snapshot() == std::vector<double>{ 2.0, 3.0, 4.0 });
}

TEST_CASE("FrameRing::Clear empties the ring and it is reusable", "[frameprobe]")
{
	FrameRing ring(4);
	ring.Push(1.0);
	ring.Push(2.0);
	ring.Clear();
	CHECK(ring.Size() == 0);
	CHECK(ring.Snapshot().empty());

	ring.Push(5.0);  // reuse after clear starts fresh
	CHECK(ring.Snapshot() == std::vector<double>{ 5.0 });
}

TEST_CASE("BucketClock credits a single bucket", "[frameprobe]")
{
	BucketClock clock;
	clock.Enter(Bucket::Message, 0.0);
	clock.Exit(10.0);

	const auto totals = clock.TakeTotals();
	CHECK_THAT(totals[kMessage], WithinAbs(10.0, 1e-9));
	CHECK(totals[kOutside] == 0.0);
	CHECK(totals[kAdvance] == 0.0);
	CHECK(totals[kDisplay] == 0.0);

	const auto again = clock.TakeTotals();
	CHECK(again[kMessage] == 0.0);
}

TEST_CASE("BucketClock times nested buckets exclusively", "[frameprobe]")
{
	BucketClock clock;
	clock.Enter(Bucket::Advance, 0.0);
	clock.Enter(Bucket::Message, 4.0);
	CHECK(clock.Current() == Bucket::Message);
	clock.Exit(10.0);
	CHECK(clock.Current() == Bucket::Advance);
	clock.Exit(15.0);
	CHECK(clock.Current() == Bucket::Outside);

	const auto totals = clock.TakeTotals();
	CHECK_THAT(totals[kAdvance], WithinAbs(9.0, 1e-9));
	CHECK_THAT(totals[kMessage], WithinAbs(6.0, 1e-9));
}

TEST_CASE("BucketClock ignores calls nested deeper than 8", "[frameprobe]")
{
	BucketClock clock;
	for (int i = 0; i < 9; ++i) {
		clock.Enter(Bucket::Display, static_cast<double>(i));
	}
	for (int i = 0; i < 9; ++i) {
		clock.Exit(static_cast<double>(20 + i));
	}
	CHECK(clock.Current() == Bucket::Outside);

	const auto totals = clock.TakeTotals();
	CHECK_THAT(totals[kDisplay], WithinAbs(28.0, 1e-9));
}

TEST_CASE("OutsideMs clamps at zero", "[frameprobe]")
{
	FrameRecord over = Frame(10.0);
	over.bucketMs[kMessage] = 4.0;
	over.bucketMs[kAdvance] = 4.0;
	over.bucketMs[kDisplay] = 4.0;
	CHECK(OutsideMs(over) == 0.0);

	FrameRecord under = Frame(30.0);
	under.bucketMs[kMessage] = 5.0;
	under.bucketMs[kAdvance] = 10.0;
	under.bucketMs[kDisplay] = 5.0;
	CHECK_THAT(OutsideMs(under), WithinAbs(10.0, 1e-9));
}

TEST_CASE("BurstTracker ignores frames with no open burst", "[frameprobe]")
{
	BurstTracker tracker;
	CHECK_FALSE(tracker.OnFrame(Frame(50.0)).has_value());
	CHECK_FALSE(tracker.IsOpen());
}

TEST_CASE("BurstTracker closes after four quiet frames", "[frameprobe]")
{
	BurstTracker tracker;
	const auto   pre = Flat(10, 33.0);
	CHECK_FALSE(tracker.OnRefresh("Container", 922, pre).has_value());

	const std::vector<double> frames{ 140.0, 33.0, 33.0, 33.0, 33.0 };
	for (std::size_t i = 0; i + 1 < frames.size(); ++i) {
		CHECK_FALSE(tracker.OnFrame(Frame(frames[i])).has_value());
	}
	const auto summary = tracker.OnFrame(Frame(frames.back()));
	REQUIRE(summary.has_value());
	CHECK(summary->menu == "Container");
	CHECK(summary->count == 922);
	CHECK(summary->frames == 5);
	CHECK(summary->refreshes == 1);
	REQUIRE(summary->baselineMs.has_value());
	CHECK_THAT(*summary->baselineMs, WithinAbs(33.0, 1e-9));
	CHECK_THAT(summary->peak.frameMs, WithinAbs(140.0, 1e-9));
	CHECK_THAT(summary->avgFrameMs, WithinAbs((140.0 + (4 * 33.0)) / 5.0, 1e-9));
	CHECK_FALSE(tracker.IsOpen());
}

TEST_CASE("BurstTracker extends on each refresh", "[frameprobe]")
{
	BurstTracker tracker;
	const auto   pre = Flat(10, 33.0);
	for (int i = 0; i < 3; ++i) {
		CHECK_FALSE(tracker.OnRefresh("Container", 922, pre).has_value());
		CHECK_FALSE(tracker.OnFrame(Frame(140.0)).has_value());
	}
	for (int i = 0; i < 3; ++i) {
		CHECK_FALSE(tracker.OnFrame(Frame(33.0)).has_value());
	}
	const auto summary = tracker.OnFrame(Frame(33.0));
	REQUIRE(summary.has_value());
	CHECK(summary->refreshes == 3);
	CHECK(summary->frames == 7);
}

TEST_CASE("BurstTracker reports no baseline with fewer than 8 pre-frames", "[frameprobe]")
{
	BurstTracker tracker;
	const auto   pre = Flat(7, 33.0);
	tracker.OnRefresh("Inventory", 674, pre);
	std::optional<BurstSummary> summary;
	for (int i = 0; i < 5 && !summary; ++i) {
		summary = tracker.OnFrame(Frame(30.0));
	}
	REQUIRE(summary.has_value());
	CHECK_FALSE(summary->baselineMs.has_value());
}

TEST_CASE("BurstTracker closes on a menu change", "[frameprobe]")
{
	BurstTracker tracker;
	const auto   pre = Flat(10, 33.0);
	tracker.OnRefresh("Container", 922, pre);
	tracker.OnFrame(Frame(140.0));

	const auto summary = tracker.OnRefresh("Barter", 467, pre);
	REQUIRE(summary.has_value());
	CHECK(summary->menu == "Container");
	CHECK(summary->frames == 1);
	CHECK(tracker.IsOpen());
}

TEST_CASE("BurstTracker caps a burst at 600 frames", "[frameprobe]")
{
	BurstTracker                tracker;
	const auto                  pre = Flat(10, 33.0);
	std::optional<BurstSummary> summary;
	std::uint32_t               frames = 0;
	while (!summary && frames < 1000) {
		tracker.OnRefresh("Container", 922, pre);
		summary = tracker.OnFrame(Frame(140.0));
		++frames;
	}
	REQUIRE(summary.has_value());
	CHECK(frames == 600);
	CHECK(summary->frames == 600);
	CHECK_FALSE(tracker.IsOpen());
}

TEST_CASE("BurstTracker sums bucket and call totals", "[frameprobe]")
{
	BurstTracker tracker;
	const auto   pre = Flat(10, 33.0);
	tracker.OnRefresh("Container", 922, pre);
	for (int i = 0; i < 2; ++i) {
		FrameRecord f = Frame(140.0);
		f.bucketMs[kMessage] = 2.0;
		f.invld.Add(Bucket::Message, 20.0);
		f.offThread[kAdvance] = 1;
		f.steps[kRequestItemInfo].Add(Bucket::Message, 5.0);
		tracker.OnFrame(f);
	}
	std::optional<BurstSummary> summary;
	for (int i = 0; i < 4 && !summary; ++i) {
		summary = tracker.OnFrame(Frame(33.0));
	}
	REQUIRE(summary.has_value());
	CHECK_THAT(summary->totals.bucketMs[kMessage], WithinAbs(4.0, 1e-9));
	CHECK(summary->totals.invld.TotalCount() == 2);
	CHECK_THAT(summary->totals.invld.TotalMs(), WithinAbs(40.0, 1e-9));
	CHECK(summary->totals.offThread[kAdvance] == 2);
	CHECK(summary->totals.steps[kRequestItemInfo].TotalCount() == 2);
	CHECK_THAT(summary->totals.steps[kRequestItemInfo].TotalMs(), WithinAbs(10.0, 1e-9));
}

TEST_CASE("BurstTracker Reset drops the open burst", "[frameprobe]")
{
	BurstTracker tracker;
	const auto   pre = Flat(10, 33.0);
	tracker.OnRefresh("Container", 922, pre);
	tracker.Reset();
	CHECK_FALSE(tracker.IsOpen());
	for (int i = 0; i < 4; ++i) {
		CHECK_FALSE(tracker.OnFrame(Frame(33.0)).has_value());
	}
}

TEST_CASE("BurstTracker reuses the previous baseline for a burst that reopens soon", "[frameprobe]")
{
	BurstTracker tracker;
	tracker.OnRefresh("Container", 922, Flat(10, 33.0));
	std::optional<BurstSummary> first;
	for (int i = 0; i < 5 && !first; ++i) {
		first = tracker.OnFrame(Frame(140.0));
	}
	REQUIRE(first.has_value());

	tracker.OnFrame(Frame(140.0));
	tracker.OnRefresh("Container", 921, Flat(16, 140.0));
	std::optional<BurstSummary> second;
	for (int i = 0; i < 5 && !second; ++i) {
		second = tracker.OnFrame(Frame(140.0));
	}
	REQUIRE(second.has_value());
	REQUIRE(second->baselineMs.has_value());
	CHECK_THAT(*second->baselineMs, WithinAbs(33.0, 1e-9));
}

TEST_CASE("BurstTracker takes a fresh baseline once the ring has refilled", "[frameprobe]")
{
	BurstTracker tracker;
	tracker.OnRefresh("Container", 922, Flat(10, 33.0));
	std::optional<BurstSummary> first;
	for (int i = 0; i < 5 && !first; ++i) {
		first = tracker.OnFrame(Frame(140.0));
	}
	REQUIRE(first.has_value());

	for (std::size_t i = 0; i < BurstTracker::kBaselineReuseFrames; ++i) {
		tracker.OnFrame(Frame(25.0));
	}
	tracker.OnRefresh("Container", 921, Flat(16, 25.0));
	std::optional<BurstSummary> second;
	for (int i = 0; i < 5 && !second; ++i) {
		second = tracker.OnFrame(Frame(140.0));
	}
	REQUIRE(second.has_value());
	REQUIRE(second->baselineMs.has_value());
	CHECK_THAT(*second->baselineMs, WithinAbs(25.0, 1e-9));
}

TEST_CASE("FormatBurst prints the summary line", "[frameprobe]")
{
	BurstSummary s;
	s.menu = "Container";
	s.count = 922;
	s.refreshes = 170;
	s.frames = 176;
	s.baselineMs = 33.0;
	s.avgFrameMs = 141.2;
	s.peak.frameMs = 168.6;
	s.totals.frameMs = 141.2 * 176;
	for (int i = 0; i < 170; ++i) {
		s.totals.invld.Add(Bucket::Message, 23.0);
	}

	const std::string line = FormatBurst(s);
	CHECK(line.starts_with("I5 frameprobe [Container] N=922 refreshes=170 frames=176 | base 33.0 avg 141.2 peak 168.6 ms"));
	CHECK(line.find("invld 170x 23.0/call (msg 170 adv 0 disp 0 out 0)") != std::string::npos);
	CHECK(line.find("offthread") == std::string::npos);
	CHECK(line.find(" | list") == std::string::npos);

	s.baselineMs.reset();
	s.totals.offThread[kAdvance] = 3;
	s.totals.steps[static_cast<std::size_t>(ListStep::InvalidateData)].Add(Bucket::Message, 228.0);
	s.totals.steps[static_cast<std::size_t>(ListStep::Proc0)].Add(Bucket::Message, 150.5);
	for (int i = 0; i < 4; ++i) {
		s.totals.steps[kRequestItemInfo].Add(Bucket::Message, 7.0);
	}
	s.totals.steps[static_cast<std::size_t>(ListStep::ItemInfoCallback)].Add(Bucket::Message, 2.0);
	s.totals.steps[static_cast<std::size_t>(ListStep::PerkEntry)].Add(Bucket::Message, 19.5);
	s.totals.steps[static_cast<std::size_t>(ListStep::SubUserEvent)].Add(Bucket::Outside, 141.0);
	s.totals.steps[static_cast<std::size_t>(ListStep::CraftConfirm)].Add(Bucket::Outside, 140.0);
	const std::string noBase = FormatBurst(s);
	CHECK(noBase.find("base n/a") != std::string::npos);
	CHECK(noBase.ends_with(" | list inv 1x 228.0 p0 1x 150.5 rq 4x 28.0 cb 1x 2.0 perk 1x 19.5 sev 1x 141.0 ccb 1x 140.0 ms | offthread msg 0 adv 3 disp 0 out 0"));
}

TEST_CASE("BurstTracker takes a fresh baseline when a different menu opens a burst", "[frameprobe]")
{
	BurstTracker tracker;
	tracker.OnRefresh("Container", 922, Flat(10, 33.0));
	tracker.OnFrame(Frame(140.0));
	const auto closed = tracker.OnRefresh("Barter", 365, Flat(16, 20.0));
	REQUIRE(closed.has_value());
	std::optional<BurstSummary> second;
	for (int i = 0; i < 5 && !second; ++i) {
		second = tracker.OnFrame(Frame(140.0));
	}
	REQUIRE(second.has_value());
	REQUIRE(second->baselineMs.has_value());
	CHECK_THAT(*second->baselineMs, WithinAbs(20.0, 1e-9));
}
