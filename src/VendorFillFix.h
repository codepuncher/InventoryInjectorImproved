#pragma once

namespace InventoryInjectorImproved::VendorFillFix
{
	void               Install();
	[[nodiscard]] bool IsInstalled();
	[[nodiscard]] bool IsBlocked();
	void               SetVerify(bool a_on);
}
