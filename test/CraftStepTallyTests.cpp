#include <catch2/catch_test_macros.hpp>

#include "CraftStepTally.h"

#include <array>
#include <cstdint>
#include <string>

using InventoryInjectorImproved::CraftStep;
using InventoryInjectorImproved::CraftStepTally;
using InventoryInjectorImproved::DecodeCallTarget;
using InventoryInjectorImproved::FormatCraftLine;

TEST_CASE("CraftStepTally sums count and time per step", "[craftsteps]")
{
	CraftStepTally tally;
	CHECK(tally.Empty());
	tally.Add(CraftStep::Condition, 100);
	tally.Add(CraftStep::Condition, 100);
	tally.Add(CraftStep::Rebuild, 1000);

	CHECK(tally.Count(CraftStep::Condition) == 2);
	CHECK(tally.Ns(CraftStep::Condition) == 200);
	CHECK(tally.Count(CraftStep::Notify) == 0);
	CHECK_FALSE(tally.Empty());

	tally.Clear();
	CHECK(tally.Empty());
}

TEST_CASE("FormatCraftLine reports rest of rebuild and remainder", "[craftsteps]")
{
	CraftStepTally tally;
	tally.Add(CraftStep::Rebuild, 170'000'000);
	for (int i = 0; i < 614; ++i) {
		tally.Add(CraftStep::Condition, i == 0 ? 160'000'000 - 613 : 1);
	}
	tally.Add(CraftStep::Invalidate, 3'000'000);
	tally.Add(CraftStep::Consume, 1'000'000);

	CHECK(FormatCraftLine(tally, 180'000'000) ==
		  "I5 craftprobe: confirm 180.0 ms | consume 1.0 | notify 0.0 | xp 0.0 | story 0.0 | crafted 0.0 | "
		  "rebuild 170.0 (clear 0.0, cond 614x 160.0, append 0x 0.0, sort 0.0, kwform 0x 0.0, mapcopy 0x 0.0, "
		  "lookup 0x 0.0, mapfree 0x 0.0, populate 0.0 (getlist 0.0, resize 0.0, name 0x 0.0, setmember 0x 0.0, "
		  "pushback 0x 0.0, release 0x 0.0, create+rest 0.0), getmember 0.0, invld 3.0, finish 0.0, rest 7.0) | "
		  "sound 0.0 | "
		  "remainder 9.0");
}

TEST_CASE("FormatCraftLine subtracts every rebuild phase from rest", "[craftsteps]")
{
	CraftStepTally tally;
	tally.Add(CraftStep::Rebuild, 20'000'000);
	for (const auto step : {
			 CraftStep::Clear,
			 CraftStep::Condition,
			 CraftStep::Append,
			 CraftStep::Sort,
			 CraftStep::KeywordForm,
			 CraftStep::MapCopy,
			 CraftStep::MapDestroy,
			 CraftStep::Populate,
			 CraftStep::GetMember,
			 CraftStep::Invalidate,
			 CraftStep::Finish,
		 }) {
		tally.Add(step, 1'000'000);
	}
	tally.Add(CraftStep::MapLookup, 500'000);
	tally.Add(CraftStep::MapLookup, 500'000);

	CHECK(FormatCraftLine(tally, 20'000'000) ==
		  "I5 craftprobe: confirm 20.0 ms | consume 0.0 | notify 0.0 | xp 0.0 | story 0.0 | crafted 0.0 | "
		  "rebuild 20.0 (clear 1.0, cond 1x 1.0, append 1x 1.0, sort 1.0, kwform 1x 1.0, mapcopy 1x 1.0, "
		  "lookup 2x 1.0, mapfree 1x 1.0, populate 1.0 (getlist 0.0, resize 0.0, name 0x 0.0, setmember 0x 0.0, "
		  "pushback 0x 0.0, release 0x 0.0, create+rest 1.0), getmember 1.0, invld 1.0, finish 1.0, rest 8.0) | "
		  "sound 0.0 | "
		  "remainder 0.0");
}

TEST_CASE("FormatCraftLine subtracts every populate phase from create+rest only", "[craftsteps]")
{
	CraftStepTally tally;
	tally.Add(CraftStep::Rebuild, 20'000'000);
	tally.Add(CraftStep::Populate, 12'000'000);
	tally.Add(CraftStep::ListGet, 1'000'000);
	tally.Add(CraftStep::ListResize, 2'000'000);
	tally.Add(CraftStep::Name, 500'000);
	tally.Add(CraftStep::Name, 500'000);
	for (int i = 0; i < 3; ++i) {
		tally.Add(CraftStep::SetMember, 1'000'000);
	}
	tally.Add(CraftStep::PushBack, 1'000'000);
	tally.Add(CraftStep::Release, 1'000'000);

	CHECK(FormatCraftLine(tally, 20'000'000) ==
		  "I5 craftprobe: confirm 20.0 ms | consume 0.0 | notify 0.0 | xp 0.0 | story 0.0 | crafted 0.0 | "
		  "rebuild 20.0 (clear 0.0, cond 0x 0.0, append 0x 0.0, sort 0.0, kwform 0x 0.0, mapcopy 0x 0.0, "
		  "lookup 0x 0.0, mapfree 0x 0.0, populate 12.0 (getlist 1.0, resize 2.0, name 2x 1.0, setmember 3x 3.0, "
		  "pushback 1x 1.0, release 1x 1.0, create+rest 3.0), getmember 0.0, invld 0.0, finish 0.0, rest 8.0) | "
		  "sound 0.0 | remainder 0.0");
}

TEST_CASE("FormatCraftLine clamps negative rest and remainder to zero", "[craftsteps]")
{
	CraftStepTally tally;
	tally.Add(CraftStep::Rebuild, 1'000'000);
	tally.Add(CraftStep::Condition, 2'000'000);
	tally.Add(CraftStep::Populate, 1'000'000);
	tally.Add(CraftStep::SetMember, 2'000'000);

	const std::string line = FormatCraftLine(tally, 500'000);
	CHECK(line.find("create+rest 0.0") != std::string::npos);
	CHECK(line.find(", rest 0.0") != std::string::npos);
	CHECK(line.find("remainder 0.0") != std::string::npos);
}

TEST_CASE("DecodeCallTarget follows rel32", "[craftsteps]")
{
	constexpr std::array<std::uint8_t, 5> forward{ 0xE8, 0x10, 0x00, 0x00, 0x00 };
	constexpr std::array<std::uint8_t, 5> backward{ 0xE8, 0xFB, 0xFF, 0xFF, 0xFF };
	constexpr std::array<std::uint8_t, 5> jump{ 0xE9, 0x10, 0x00, 0x00, 0x00 };

	CHECK(DecodeCallTarget(forward, 0x1000) == 0x1015);
	CHECK(DecodeCallTarget(backward, 0x1000) == 0x1000);
	CHECK_FALSE(DecodeCallTarget(jump, 0x1000).has_value());
}
