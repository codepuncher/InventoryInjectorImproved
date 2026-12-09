#pragma once

#include <cstdint>

namespace InventoryInjectorImproved::CraftConfirmProbe
{
	void Install();

	void BeginCraft();

	void EndCraft(std::int64_t a_confirmNs);
}
