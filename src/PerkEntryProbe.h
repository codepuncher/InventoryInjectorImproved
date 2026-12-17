#pragma once

#include <cstdint>

namespace InventoryInjectorImproved::PerkEntryProbe
{
	void Install();

	void LogBurst();

	void ClearTallies();

	[[nodiscard]] std::int64_t CountedNs();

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
