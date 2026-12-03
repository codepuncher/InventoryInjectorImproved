#pragma once

namespace InventoryInjectorImproved::PerkEntryProbe
{
	void Install();

	class RequestScope
	{
	public:
		RequestScope();
		~RequestScope();
		RequestScope(const RequestScope&) = delete;
		RequestScope(RequestScope&&) = delete;
		RequestScope& operator=(const RequestScope&) = delete;
		RequestScope& operator=(RequestScope&&) = delete;
	};
}
