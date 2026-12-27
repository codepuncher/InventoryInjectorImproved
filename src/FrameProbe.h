#pragma once

#include <cstdint>
#include <utility>

#ifdef I5_FRAME_PROBE
#	include "FrameSpike.h"

#	include <chrono>
#	include <optional>

#	include <spdlog/spdlog.h>
#endif

namespace InventoryInjectorImproved::FrameProbe
{
#ifdef I5_FRAME_PROBE
	/**
	 * The caller must already have reserved the trampoline budget in
	 * TrampolineBudget.h through a single SKSE::AllocTrampoline call.
	 */
	void Install();

	void LogBuildSource();

	[[nodiscard]] bool OnMainThread();

	[[nodiscard]] double NowMs() noexcept;

	[[nodiscard]] std::optional<double> NormalFrameMs();

	class CreateScope
	{
	public:
		CreateScope();
		~CreateScope();
		CreateScope(const CreateScope&) = delete;
		CreateScope(CreateScope&&) = delete;
		CreateScope& operator=(const CreateScope&) = delete;
		CreateScope& operator=(CreateScope&&) = delete;

	private:
		BucketClock& _clock;
	};

	void NoteRefresh(const char* a_menu, std::uint32_t a_count);

	void NoteProcessList(std::int64_t a_totalUs, std::int64_t a_i4Us);

	void NoteListStep(ListStep a_step, std::int64_t a_nanoseconds);

	namespace detail
	{
		void NoteInvalidateListData(std::int64_t a_microseconds);
	}

	/**
	 * Timing is skipped unless debug logging is on.
	 */
	template <class F>
	void TimeInvalidateListData(F&& a_fn)
	{
		if (!spdlog::should_log(spdlog::level::debug)) {
			std::forward<F>(a_fn)();
			return;
		}
		const auto t0 = std::chrono::steady_clock::now();
		std::forward<F>(a_fn)();
		const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
		detail::NoteInvalidateListData(us);
	}
#else
	inline void Install() {}
	inline void LogBuildSource() {}
	inline void NoteRefresh([[maybe_unused]] const char* a_menu, [[maybe_unused]] std::uint32_t a_count) {}
	inline void NoteProcessList([[maybe_unused]] std::int64_t a_totalUs, [[maybe_unused]] std::int64_t a_i4Us) {}

	template <class F>
	void TimeInvalidateListData(F&& a_fn)
	{
		std::forward<F>(a_fn)();
	}
#endif
}
