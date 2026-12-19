#include <catch2/catch_test_macros.hpp>

#include "ContainerStepTally.h"

#include <string>

using InventoryInjectorImproved::ContainerStep;
using InventoryInjectorImproved::ContainerStepTally;
using InventoryInjectorImproved::FormatBarterFillLine;
using InventoryInjectorImproved::FormatBarterLine;
using InventoryInjectorImproved::FormatContainerLine;
using InventoryInjectorImproved::FormatPartialLine;

TEST_CASE("ContainerStepTally sums count, time and perk time per step", "[containersteps]")
{
	ContainerStepTally tally;
	CHECK(tally.Empty());
	tally.Add(ContainerStep::BestInClass, 100, 80);
	tally.Add(ContainerStep::BestInClass, 100, 70);
	tally.Add(ContainerStep::Rebuild, 1000, 150);

	CHECK(tally.Count(ContainerStep::BestInClass) == 2);
	CHECK(tally.Ns(ContainerStep::BestInClass) == 200);
	CHECK(tally.PerkNs(ContainerStep::BestInClass) == 150);
	CHECK(tally.Count(ContainerStep::Sort) == 0);
	CHECK_FALSE(tally.Empty());

	tally.Clear();
	CHECK(tally.Empty());
}

TEST_CASE("FormatContainerLine reports the rebuild time outside every timed step", "[containersteps]")
{
	ContainerStepTally tally;
	tally.Add(ContainerStep::Rebuild, 1'150'000'000, 1'080'000'000);
	tally.Add(ContainerStep::Partial, 400'000, 0);
	for (int i = 0; i < 4; ++i) {
		tally.Add(ContainerStep::BestInClass, 270'000'000, 269'000'000);
	}
	tally.Add(ContainerStep::Invalidate, 38'000'000, 0);

	CHECK(FormatContainerLine(tally) ==
		  "I5 containerprobe: rebuild 1x 1150.0 (perk 1080.0) | partial 1x 0.4 (perk 0.0) | fill 0x 0.0 (perk 0.0) | "
		  "refs 0x 0.0 (perk 0.0) | sort 0x 0.0 (perk 0.0) | enabled 0x 0.0 (perk 0.0) | mark 0x 0.0 (perk 0.0) | "
		  "bic 4x 1080.0 (perk 1076.0) | bicfinish 0x 0.0 (perk 0.0) | select 0x 0.0 (perk 0.0) | "
		  "invld 1x 38.0 (perk 0.0) | rest 31.6 (perk 4.0)");
}

TEST_CASE("FormatContainerLine clamps a negative rest to zero", "[containersteps]")
{
	ContainerStepTally tally;
	tally.Add(ContainerStep::Rebuild, 1'000'000, 0);
	tally.Add(ContainerStep::Sort, 2'000'000, 1'000'000);

	const std::string line = FormatContainerLine(tally);
	CHECK(line.ends_with("rest 0.0 (perk 0.0)"));
}

TEST_CASE("FormatPartialLine reports partial and add time outside their timed calls", "[containersteps]")
{
	ContainerStepTally tally;
	tally.Add(ContainerStep::Partial, 900'000'000, 1'000'000);
	tally.Add(ContainerStep::Remove, 1'000'000, 0);
	tally.Add(ContainerStep::Actor, 500'000, 0);
	tally.Add(ContainerStep::AddPlayer, 100'000'000, 0);
	tally.Add(ContainerStep::AddOwner, 790'000'000, 1'000'000);
	tally.Add(ContainerStep::Collect, 880'000'000, 0);
	tally.Add(ContainerStep::Collect, 5'000'000, 0);
	tally.Add(ContainerStep::Create, 2'000'000, 1'000'000);

	CHECK(FormatPartialLine(tally) ==
		  "I5 containerprobe partial: remove 1x 1.0 (perk 0.0) | actor 1x 0.5 (perk 0.0) | addplayer 1x 100.0 (perk 0.0) | "
		  "addowner 1x 790.0 (perk 1.0) | rest 8.5 (perk 0.0) || add: collect 2x 885.0 (perk 0.0) | filter 0x 0.0 (perk 0.0) | "
		  "create 1x 2.0 (perk 1.0) | set 0x 0.0 (perk 0.0) | rest 3.0 (perk 0.0)");
}

TEST_CASE("FormatBarterLine reports the barter rebuild time outside its timed steps", "[containersteps]")
{
	ContainerStepTally tally;
	tally.Add(ContainerStep::Rebuild, 120'000'000, 50'000'000);
	tally.Add(ContainerStep::Partial, 10'000'000, 0);
	tally.Add(ContainerStep::BestInClass, 30'000'000, 25'000'000);
	tally.Add(ContainerStep::BestInClass, 20'000'000, 20'000'000);
	tally.Add(ContainerStep::Select, 5'000'000, 0);

	CHECK(FormatBarterLine(tally) ==
		  "I5 barterprobe: rebuild 1x 120.0 (perk 50.0) | partial 1x 10.0 (perk 0.0) | fill 0x 0.0 (perk 0.0) | "
		  "bic 2x 50.0 (perk 45.0) | bicfinish 0x 0.0 (perk 0.0) | select 1x 5.0 (perk 0.0) | rest 55.0 (perk 5.0)");
}

TEST_CASE("FormatBarterFillLine reports fill and add time outside their timed calls", "[containersteps]")
{
	ContainerStepTally tally;
	tally.Add(ContainerStep::Fill, 110'000'000, 0);
	tally.Add(ContainerStep::AddPlayer, 60'000'000, 0);
	tally.Add(ContainerStep::AddOwner, 45'000'000, 0);
	tally.Add(ContainerStep::Entry, 70'000'000, 0);
	tally.Add(ContainerStep::Entry, 20'000'000, 0);
	tally.Add(ContainerStep::Filter, 1'000'000, 0);
	tally.Add(ContainerStep::Create, 4'000'000, 0);
	tally.Add(ContainerStep::SetData, 6'000'000, 1'000'000);

	CHECK(FormatBarterFillLine(tally) ==
		  "I5 barterprobe fill: addplayer 1x 60.0 (perk 0.0) | addvendor 1x 45.0 (perk 0.0) | rest 5.0 (perk 0.0) || "
		  "add: entry 2x 90.0 (perk 0.0) | filter 1x 1.0 (perk 0.0) | create 1x 4.0 (perk 0.0) | set 1x 6.0 (perk 1.0) | "
		  "rest 4.0 (perk 0.0)");
}
