#pragma once

namespace InventoryInjectorImproved::CollectEntriesFix
{
	void               Install();
	[[nodiscard]] bool IsInstalled();
	void               SetVerify(bool a_on);
}
