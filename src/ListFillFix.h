#pragma once

#include <cstdint>

namespace InventoryInjectorImproved::ListFillFix
{
	enum class List : std::uint8_t
	{
		Vendor,
		Container,
		Inventory,
	};

	void               Install();
	[[nodiscard]] bool IsInstalled(List a_list);
	[[nodiscard]] bool IsBlocked();
	void               SetVerify(bool a_on);
}
