#pragma once

namespace RE
{
	class BarterMenu;
}

namespace InventoryInjectorImproved::BarterChestUpdate
{
	using RebuildFn = void(RE::BarterMenu*);

	void               Install();
	[[nodiscard]] bool IsInstalled();
	void               SetVerify(bool a_on);
	void               Rebuild(RE::BarterMenu* a_menu, RebuildFn* a_rebuild);
}
