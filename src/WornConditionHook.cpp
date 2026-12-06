#include "PCH.h"

#include "WornConditionHook.h"

#include "Features.h"
#include "WornConditionCache.h"

#include <atomic>
#include <cstdint>
#include <thread>  // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl

namespace InventoryInjectorImproved::WornConditionHook
{
	namespace
	{
		using Condition = RE::SCRIPT_FUNCTION::Condition_t;
		using FunctionID = RE::FUNCTION_DATA::FunctionID;

		constexpr auto kWornHasKeyword = static_cast<std::uint16_t>(FunctionID::kWornHasKeyword);
		constexpr auto kWornApparelHasKeywordCount = static_cast<std::uint16_t>(FunctionID::kWornApparelHasKeywordCount);

		std::atomic<std::thread::id>& PassThread()
		{
			static std::atomic<std::thread::id> id;

			return id;
		}

		bool OnPassThread()
		{
			return PassThread().load(std::memory_order_acquire) == std::this_thread::get_id();
		}

		WornConditionCache& Cache()
		{
			static WornConditionCache cache;

			return cache;
		}

		bool& VerifyFlag()
		{
			static bool on = false;

			return on;
		}

		template <std::uint16_t Function>
		Condition*& Original()
		{
			static Condition* original = nullptr;

			return original;
		}

		RE::FormID FormIDOf(const void* a_form)
		{
			const auto* form = static_cast<const RE::TESForm*>(a_form);

			return form ? form->GetFormID() : 0;
		}

		template <std::uint16_t Function>
		void CheckHit(RE::TESObjectREFR* a_thisObj, void* a_param1, void* a_param2, const WornConditionAnswer& a_cached)
		{
			double     value = 0.0;
			const bool ok = Original<Function>()(a_thisObj, a_param1, a_param2, value);
			if (ok == a_cached.ok && value == a_cached.value) {
				return;
			}
			logger::warn(
				"WornConditionHook verify: function {} subject {:08X} keyword {:08X} cached ({}, {}) vanilla ({}, {})",
				Function,
				FormIDOf(a_thisObj),
				FormIDOf(a_param1),
				a_cached.ok,
				a_cached.value,
				ok,
				value);
		}

		template <std::uint16_t Function>
		bool Thunk(RE::TESObjectREFR* a_thisObj, void* a_param1, void* a_param2, double& a_result)
		{
			auto& cache = Cache();
			if (!Features::IsEnabled() || !OnPassThread() || !cache.InPass()) {
				return Original<Function>()(a_thisObj, a_param1, a_param2, a_result);
			}
			const WornConditionKey key{
				.function = Function,
				.subject = reinterpret_cast<std::uintptr_t>(a_thisObj),
				.param1 = reinterpret_cast<std::uintptr_t>(a_param1),
				.param2 = reinterpret_cast<std::uintptr_t>(a_param2),
			};
			if (const auto cached = cache.Find(key)) {
				if (VerifyFlag()) {
					CheckHit<Function>(a_thisObj, a_param1, a_param2, *cached);
				}
				a_result = cached->value;

				return cached->ok;
			}
			const bool ok = Original<Function>()(a_thisObj, a_param1, a_param2, a_result);
			cache.Store(key, { .ok = ok, .value = a_result });

			return ok;
		}

		template <std::uint16_t Function>
		bool Patch(const char* a_name)
		{
			auto* command = RE::SCRIPT_FUNCTION::LocateScriptCommand(a_name);
			if (!command || !command->conditionFunction) {
				logger::warn("WornConditionHook: {} not found", a_name);

				return false;
			}
			Original<Function>() = command->conditionFunction;
			command->conditionFunction = &Thunk<Function>;

			return true;
		}
	}

	void Install()
	{
		const bool count = Patch<kWornApparelHasKeywordCount>("WornApparelHasKeywordCount");
		const bool worn = Patch<kWornHasKeyword>("WornHasKeyword");
		logger::info("WornConditionHook: caching WornApparelHasKeywordCount {}, WornHasKeyword {}", count, worn);
	}

	PassScope::PassScope()
	{
		std::thread::id none;
		if (!PassThread().compare_exchange_strong(none, std::this_thread::get_id(), std::memory_order_acq_rel) && !OnPassThread()) {
			return;
		}
		Cache().EnterPass();
		_entered = true;
	}

	PassScope::~PassScope()
	{
		if (!_entered) {
			return;
		}
		const auto stats = Cache().ExitPass();
		if (stats) {
			PassThread().store({}, std::memory_order_release);
		}
		if (!stats || stats->hits + stats->misses == 0 || !spdlog::should_log(spdlog::level::debug)) {
			return;
		}
		try {
			logger::debug("I5 worn conditions: {} hits, {} misses", stats->hits, stats->misses);
		} catch (...) {  // NOLINT(bugprone-empty-catch): a failed log has no channel to report, and rethrowing would terminate
		}
	}

	void SetVerify(bool a_on)
	{
		VerifyFlag() = a_on;
	}
}
