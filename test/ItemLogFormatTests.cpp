#include <catch2/catch_test_macros.hpp>

#include "ItemLogFormat.h"

namespace ItemLogFormat = InventoryInjectorImproved::ItemLogFormat;

TEST_CASE("ItemLogFormat names a reference with its form ID", "[itemlog]")
{
	CHECK(ItemLogFormat::Ref("Belethor", 0x00013BA1) == "Belethor [00013BA1]");
	CHECK(ItemLogFormat::Ref("", 0xFF000801) == "unnamed [FF000801]");
}

TEST_CASE("ItemLogFormat writes a move with its action number", "[itemlog]")
{
	CHECK(ItemLogFormat::Move(3, 12, "Iron Arrow [0001397D]", "merchant chest of Belethor [00013BA1]", "player") ==
		  "item log: action 3: 12x Iron Arrow [0001397D] from merchant chest of Belethor [00013BA1] to player");
}

TEST_CASE("ItemLogFormat writes menu, chest, load and list size lines", "[itemlog]")
{
	const ItemLogFormat::EntryCounts counts{ .changes = 40, .base = 7 };
	CHECK(ItemLogFormat::MenuOpen("BarterMenu", "Belethor [00013BA1]", counts) ==
		  "item log: BarterMenu opened for Belethor [00013BA1], 40 changed + 7 base entries");
	CHECK(ItemLogFormat::MerchantChest("chest [000A1B2C]", counts) == "item log: merchant chest chest [000A1B2C], 40 changed + 7 base entries");
	CHECK(ItemLogFormat::Load("Save 12", "Whiterun [0001A26F]", counts) ==
		  "item log: loaded save Save 12 in Whiterun [0001A26F], player has 40 changed + 7 base entries");
	CHECK(ItemLogFormat::Load("", "Whiterun [0001A26F]", counts).starts_with("item log: loaded save unknown in"));
	CHECK(ItemLogFormat::ListSizes(780, counts) == " | 780 rows, player has 40 changed + 7 base entries");
}
