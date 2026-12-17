#include <catch2/catch_test_macros.hpp>

#include "ContainerStepTally.h"

#include <string>

using InventoryInjectorImproved::ContainerStep;
using InventoryInjectorImproved::ContainerStepTally;
using InventoryInjectorImproved::FormatContainerLine;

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
