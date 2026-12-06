#pragma once

namespace InventoryInjectorImproved::WornConditionHook
{
	void Install();

	class PassScope
	{
	public:
		PassScope();
		~PassScope();
		PassScope(const PassScope&) = delete;
		PassScope(PassScope&&) = delete;
		PassScope& operator=(const PassScope&) = delete;
		PassScope& operator=(PassScope&&) = delete;

	private:
		bool _entered{ false };
	};

	void SetVerify(bool a_on);
}
