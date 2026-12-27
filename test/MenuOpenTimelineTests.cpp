#include <catch2/catch_test_macros.hpp>

#include "MenuOpenTimeline.h"

using namespace InventoryInjectorImproved;

namespace
{
	FrameRecord Frame(double a_ms)
	{
		return { .frameMs = a_ms };
	}

	FrameRecord RefreshFrame(double a_ms, double a_listMs)
	{
		auto frame = Frame(a_ms);
		frame.steps.at(static_cast<std::size_t>(ListStep::InvalidateData)).Add(Bucket::Outside, a_listMs);
		frame.steps.at(static_cast<std::size_t>(ListStep::Proc0)).Add(Bucket::Outside, a_listMs);

		return frame;
	}
}

TEST_CASE("MenuOpenTimeline reports nothing without an open menu", "[menuopen]")
{
	MenuOpenTimeline timeline;
	CHECK_FALSE(timeline.IsTracking("BarterMenu"));
	CHECK_FALSE(timeline.OnFrame(Frame(300.0), 300.0));
}

TEST_CASE("MenuOpenTimeline keeps the frames before the list refresh", "[menuopen]")
{
	MenuOpenTimeline timeline;
	CHECK_FALSE(timeline.Begin("BarterMenu", 1010.0, 20.0));
	CHECK(timeline.IsTracking("BarterMenu"));
	CHECK_FALSE(timeline.IsTracking("InventoryMenu"));
	timeline.Opened(1, 1060.0);
	CHECK_FALSE(timeline.OnFrame(Frame(100.0), 1100.0));
	for (int i = 1; i <= 6; ++i) {
		CHECK_FALSE(timeline.OnFrame(Frame(20.0), 1100.0 + 20.0 * i));
	}
	CHECK_FALSE(timeline.OnFrame(RefreshFrame(250.0, 210.0), 1470.0));
	for (int i = 1; i <= 3; ++i) {
		CHECK_FALSE(timeline.OnFrame(Frame(20.0), 1470.0 + 20.0 * i));
	}
	const auto summary = timeline.OnFrame(Frame(20.0), 1550.0);
	REQUIRE(summary);
	CHECK(summary->menu == "BarterMenu");
	CHECK(summary->openNumber == 1);
	CHECK(summary->openedAtMs == 50.0);
	CHECK(summary->end == MenuOpenEnd::Settled);
	REQUIRE(summary->frames.size() == 12);
	CHECK(summary->frames.front().startMs == -10.0);
	CHECK(summary->frames[7].startMs == 210.0);
	CHECK(summary->SlowFrames() == 2);
	CHECK(summary->SlowMs() == 350.0);
	CHECK_FALSE(timeline.IsTracking("BarterMenu"));
}

TEST_CASE("MenuOpenTimeline restarts the quiet count on a slow frame", "[menuopen]")
{
	MenuOpenTimeline timeline;
	CHECK_FALSE(timeline.Begin("InventoryMenu", 0.0, 20.0));
	CHECK_FALSE(timeline.OnFrame(RefreshFrame(200.0, 150.0), 200.0));
	for (int i = 0; i < 3; ++i) {
		CHECK_FALSE(timeline.OnFrame(Frame(20.0), 0.0));
	}
	CHECK_FALSE(timeline.OnFrame(Frame(31.0), 0.0));
	for (int i = 0; i < 3; ++i) {
		CHECK_FALSE(timeline.OnFrame(Frame(30.0), 0.0));
	}
	CHECK(timeline.OnFrame(Frame(30.0), 0.0));
}

TEST_CASE("MenuOpenTimeline ends when the menu closes or the list never refreshes", "[menuopen]")
{
	MenuOpenTimeline timeline;
	CHECK_FALSE(timeline.Begin("ContainerMenu", 0.0, 20.0));
	timeline.Closed("BarterMenu");
	CHECK_FALSE(timeline.OnFrame(Frame(20.0), 20.0));
	timeline.Closed("ContainerMenu");
	const auto closed = timeline.OnFrame(Frame(20.0), 40.0);
	REQUIRE(closed);
	CHECK(closed->end == MenuOpenEnd::Closed);

	CHECK_FALSE(timeline.Begin("ContainerMenu", 0.0, 20.0));
	std::optional<MenuOpenSummary> summary;
	std::size_t                    frames = 0;
	while (!summary && frames < 2 * MenuOpenTimeline::kMaxFrames) {
		summary = timeline.OnFrame(Frame(20.0), 0.0);
		++frames;
	}
	REQUIRE(summary);
	CHECK(frames == MenuOpenTimeline::kMaxFrames);
	CHECK(summary->end == MenuOpenEnd::TimedOut);
}

TEST_CASE("MenuOpenTimeline waits for a refresh that processes the list", "[menuopen]")
{
	MenuOpenTimeline timeline;
	CHECK_FALSE(timeline.Begin("BarterMenu", 0.0, 20.0));
	auto suspended = Frame(20.0);
	suspended.steps.at(static_cast<std::size_t>(ListStep::InvalidateData)).Add(Bucket::Outside, 0.0);
	CHECK_FALSE(timeline.OnFrame(suspended, 0.0));
	for (int i = 0; i < 10; ++i) {
		CHECK_FALSE(timeline.OnFrame(Frame(20.0), 0.0));
	}
	CHECK_FALSE(timeline.OnFrame(RefreshFrame(250.0, 210.0), 0.0));
}

TEST_CASE("MenuOpenTimeline settles on a menu that runs slower than gameplay", "[menuopen]")
{
	MenuOpenTimeline timeline;
	CHECK_FALSE(timeline.Begin("BarterMenu", 0.0, 16.0));
	CHECK_FALSE(timeline.OnFrame(RefreshFrame(250.0, 210.0), 0.0));
	std::optional<MenuOpenSummary> summary;
	std::size_t                    frames = 0;
	while (!summary && frames < MenuOpenTimeline::kMaxFrames) {
		summary = timeline.OnFrame(Frame(33.0 + static_cast<double>(frames % 2)), 0.0);
		++frames;
	}
	REQUIRE(summary);
	CHECK(frames == MenuOpenTimeline::kSteadyFrames);
	CHECK(summary->end == MenuOpenEnd::Steady);
	CHECK(summary->SlowFrames() == 1);
	CHECK(summary->SlowMs() == 250.0);
	CHECK(summary->steadyMs == 33.5);
	CHECK(FormatMenuOpen(*summary).front().ends_with("| steady at 33.5 for 8 frames"));
}

TEST_CASE("MenuOpenTimeline counts settling only after the last refresh", "[menuopen]")
{
	MenuOpenTimeline timeline;
	SECTION("quick refresh after quiet frames")
	{
		CHECK_FALSE(timeline.Begin("BarterMenu", 0.0, 20.0));
		for (int i = 0; i < 6; ++i) {
			CHECK_FALSE(timeline.OnFrame(Frame(20.0), 0.0));
		}
		CHECK_FALSE(timeline.OnFrame(RefreshFrame(25.0, 5.0), 0.0));
		CHECK_FALSE(timeline.OnFrame(RefreshFrame(250.0, 210.0), 0.0));
	}
	SECTION("refresh as long as the frames around it")
	{
		CHECK_FALSE(timeline.Begin("BarterMenu", 0.0, 16.0));
		for (int i = 0; i < 10; ++i) {
			CHECK_FALSE(timeline.OnFrame(Frame(33.0), 0.0));
		}
		CHECK_FALSE(timeline.OnFrame(RefreshFrame(36.0, 5.0), 0.0));
		CHECK_FALSE(timeline.OnFrame(Frame(33.0), 0.0));
	}
}

TEST_CASE("MenuOpenTimeline hands back an open that another menu interrupts", "[menuopen]")
{
	MenuOpenTimeline timeline;
	CHECK_FALSE(timeline.Begin("ContainerMenu", 0.0, 20.0));
	timeline.Opened(2, 5.0);
	CHECK_FALSE(timeline.OnFrame(Frame(300.0), 300.0));
	const auto interrupted = timeline.Begin("InventoryMenu", 400.0, 20.0);
	REQUIRE(interrupted);
	CHECK(interrupted->menu == "ContainerMenu");
	CHECK(interrupted->openNumber == 2);
	CHECK(interrupted->end == MenuOpenEnd::Interrupted);
	CHECK(interrupted->frames.size() == 1);
	CHECK(timeline.IsTracking("InventoryMenu"));

	timeline.Closed("InventoryMenu");
	const auto closed = timeline.Begin("ContainerMenu", 500.0, 20.0);
	REQUIRE(closed);
	CHECK(closed->end == MenuOpenEnd::Closed);
}

TEST_CASE("FormatMenuOpen limits the slow frame lines", "[menuopen]")
{
	MenuOpenSummary summary{ .menu = "BarterMenu", .openNumber = 1, .baselineMs = 20.0 };
	summary.frames.assign(kMaxSlowFrameLines + 5, MenuOpenFrame{ .record = Frame(100.0) });
	const auto lines = FormatMenuOpen(summary);
	REQUIRE(lines.size() == kMaxSlowFrameLines + 2);
	CHECK(lines.back() == "I5 menuopen   5 shorter slow frames not shown");

	summary.frames.back().record = Frame(400.0);
	const auto longest = FormatMenuOpen(summary);
	REQUIRE(longest.size() == kMaxSlowFrameLines + 2);
	CHECK(longest.at(kMaxSlowFrameLines).starts_with("I5 menuopen   frame 25 at +0.0: 400.0 ms"));
}

TEST_CASE("MenuOpenTimeline keeps timed calls from another thread", "[menuopen]")
{
	MenuOpenTimeline timeline;
	timeline.NoteOffThread(Bucket::Message, 90.0, 5.0);
	CHECK_FALSE(timeline.Begin("ContainerMenu", 100.0, 20.0));
	timeline.NoteOffThread(Bucket::Create, 100.0, 40.0);
	timeline.NoteOffThread(Bucket::Message, 145.0, 90.0);
	timeline.NoteOffThread(Bucket::Message, 240.0, 0.4);
	timeline.Closed("ContainerMenu");
	const auto summary = timeline.OnFrame(Frame(20.0), 260.0);
	REQUIRE(summary);
	REQUIRE(summary->offThread.size() == 2);
	CHECK(summary->offThread[1].startMs == 45.0);
	CHECK(FormatMenuOpen(*summary).back() == "I5 menuopen   off thread: create 40.0 ms at +0.0, msg 90.0 ms at +45.0");
}

TEST_CASE("MenuOpenTimeline stops soon after a refresh when frames stay uneven", "[menuopen]")
{
	MenuOpenTimeline timeline;
	CHECK_FALSE(timeline.Begin("BarterMenu", 0.0, 16.0));
	CHECK_FALSE(timeline.OnFrame(RefreshFrame(250.0, 210.0), 0.0));
	std::optional<MenuOpenSummary> summary;
	std::size_t                    frames = 0;
	while (!summary && frames < MenuOpenTimeline::kMaxFrames) {
		summary = timeline.OnFrame(Frame(frames % 2 == 0 ? 16.0 : 33.0), 0.0);
		++frames;
	}
	REQUIRE(summary);
	CHECK(frames == MenuOpenTimeline::kMaxFramesAfterRefresh);
	CHECK(summary->end == MenuOpenEnd::TimedOut);
}

TEST_CASE("MenuOpenTimeline drops an open on reset", "[menuopen]")
{
	MenuOpenTimeline timeline;
	CHECK_FALSE(timeline.Begin("BarterMenu", 0.0, 20.0));
	timeline.Reset();
	CHECK_FALSE(timeline.IsTracking("BarterMenu"));
}

TEST_CASE("UnexplainedMs leaves out timed menu and list work", "[menuopen]")
{
	auto frame = RefreshFrame(300.0, 200.0);
	frame.bucketMs[static_cast<std::size_t>(Bucket::Create)] = 40.0;
	frame.bucketMs[static_cast<std::size_t>(Bucket::Message)] = 10.0;
	frame.bucketMs[static_cast<std::size_t>(Bucket::Advance)] = 5.0;
	frame.bucketMs[static_cast<std::size_t>(Bucket::Display)] = 5.0;
	CHECK(UnexplainedMs(frame) == 40.0);

	SECTION("list work inside a menu call is already counted there")
	{
		frame.steps.at(static_cast<std::size_t>(ListStep::InvalidateData)).Add(Bucket::Message, 8.0);
		CHECK(UnexplainedMs(frame) == 40.0);
	}
	SECTION("the category step contains the list step")
	{
		frame.invld.Add(Bucket::Outside, 210.0);
		CHECK(UnexplainedMs(frame) == 30.0);
	}
}

TEST_CASE("FormatMenuOpen writes a header and the slow frames", "[menuopen]")
{
	MenuOpenSummary summary{ .menu = "BarterMenu", .openNumber = 1, .baselineMs = 20.0, .openedAtMs = 50.0 };
	auto            created = Frame(100.0);
	created.bucketMs[static_cast<std::size_t>(Bucket::Create)] = 45.0;
	summary.frames.push_back({ .startMs = -10.0, .record = created });
	summary.frames.push_back({ .startMs = 90.0, .record = Frame(20.0) });
	summary.frames.push_back({ .startMs = 110.0, .record = RefreshFrame(250.0, 210.0) });
	const auto lines = FormatMenuOpen(summary);
	REQUIRE(lines.size() == 3);
	CHECK(lines[0] == "I5 menuopen [BarterMenu] open 1 since launch | 2 slow of 3 frames, 350.0 ms, longest 250.0 | base 20.0 | opened at +50.0 | settled");
	CHECK(lines[1] == "I5 menuopen   frame 1 at -10.0: 100.0 ms | create 45.0 msg 0.0 adv 0.0 disp 0.0 | unexplained 55.0");
	CHECK(lines[2] == "I5 menuopen   frame 3 at +110.0: 250.0 ms | create 0.0 msg 0.0 adv 0.0 disp 0.0 | unexplained 40.0 | list inv 1x 210.0 p0 1x 210.0 ms");

	summary.openNumber = 0;
	summary.baselineMs.reset();
	summary.openedAtMs.reset();
	summary.end = MenuOpenEnd::Closed;
	summary.frames.clear();
	CHECK(FormatMenuOpen(summary).front() == "I5 menuopen [BarterMenu] never opened | 0 slow of 0 frames, 0.0 ms, longest 0.0 | base n/a | closed");
}
