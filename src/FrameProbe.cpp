#include "PCH.h"

#include "FrameProbe.h"

#include "ContainerRebuildProbe.h"
#include "CraftConfirmProbe.h"
#include "CraftingSubMenuProbe.h"
#include "FrameSpike.h"
#include "MenuOpenProbe.h"
#include "PerkEntryProbe.h"
#include "SourceStamp.h"

#include <atomic>
#include <utility>

namespace InventoryInjectorImproved::FrameProbe
{
	namespace
	{
		using clock = std::chrono::steady_clock;
		using UpdateFn = void(RE::Main*, float);

		constexpr std::size_t kBaselineWindow = 16;

		struct ProbeState
		{
			FrameRing                                            ring{ kBaselineWindow };
			clock::time_point                                    lastFrame;
			BucketClock                                          buckets;
			FrameRecord                                          current;
			BurstTracker                                         burst;
			std::atomic<std::thread::id>                         mainThread;
			std::atomic<double>                                  normalFrameMs{ 0.0 };
			std::array<std::atomic<std::uint32_t>, kBucketCount> offThread{};
		};

		ProbeState& State()
		{
			static ProbeState state;

			return state;
		}

		REL::Relocation<UpdateFn>& OriginalUpdate()
		{
			static REL::Relocation<UpdateFn> original;

			return original;
		}

		bool DebugOn()
		{
			return spdlog::should_log(spdlog::level::debug);
		}

		void LogSummary(const std::optional<BurstSummary>& a_summary)
		{
			if (!a_summary) {
				return;
			}
			logger::debug("{}", FormatBurst(*a_summary));
			PerkEntryProbe::LogBurst();
		}

		bool ShouldTime(Bucket a_source)
		{
			if (!DebugOn()) {
				return false;
			}
			auto& s = State();
			if (!OnMainThread()) {
				s.offThread.at(static_cast<std::size_t>(a_source)).fetch_add(1, std::memory_order_relaxed);
				return false;
			}

			return true;
		}

		class BucketScope
		{
		public:
			explicit BucketScope(Bucket a_bucket) :
				_clock(State().buckets)
			{
				_clock.Enter(a_bucket, NowMs());
			}

			~BucketScope() { _clock.Exit(NowMs()); }
			BucketScope(const BucketScope&) = delete;
			BucketScope(BucketScope&&) = delete;
			BucketScope& operator=(const BucketScope&) = delete;
			BucketScope& operator=(BucketScope&&) = delete;

		private:
			BucketClock& _clock;
		};

		template <class Menu>
		struct MenuHooks
		{
			using ProcessMessageFn = RE::UI_MESSAGE_RESULTS(RE::IMenu*, RE::UIMessage&);
			using AdvanceMovieFn = void(RE::IMenu*, float, std::uint32_t);
			using PostDisplayFn = void(RE::IMenu*);

			static REL::Relocation<ProcessMessageFn>& OriginalProcessMessage()
			{
				static REL::Relocation<ProcessMessageFn> original;

				return original;
			}

			static REL::Relocation<AdvanceMovieFn>& OriginalAdvanceMovie()
			{
				static REL::Relocation<AdvanceMovieFn> original;

				return original;
			}

			static REL::Relocation<PostDisplayFn>& OriginalPostDisplay()
			{
				static REL::Relocation<PostDisplayFn> original;

				return original;
			}

			static RE::UI_MESSAGE_RESULTS ProcessMessage(RE::IMenu* a_this, RE::UIMessage& a_message)
			{
				if (!ShouldTime(Bucket::Message)) {
					const auto start = MenuOpenProbe::OffThreadStart();
					const auto result = OriginalProcessMessage()(a_this, a_message);
					MenuOpenProbe::NoteOffThread(Bucket::Message, start);

					return result;
				}
				const BucketScope                  scope{ Bucket::Message };
				const PerkEntryProbe::RequestScope perks;

				return OriginalProcessMessage()(a_this, a_message);
			}

			static void AdvanceMovie(RE::IMenu* a_this, float a_interval, std::uint32_t a_currentTime)
			{
				if (!ShouldTime(Bucket::Advance)) {
					OriginalAdvanceMovie()(a_this, a_interval, a_currentTime);

					return;
				}
				const BucketScope scope{ Bucket::Advance };
				OriginalAdvanceMovie()(a_this, a_interval, a_currentTime);
			}

			static void PostDisplay(RE::IMenu* a_this)
			{
				if (!ShouldTime(Bucket::Display)) {
					OriginalPostDisplay()(a_this);

					return;
				}
				const BucketScope scope{ Bucket::Display };
				OriginalPostDisplay()(a_this);
			}

			static void Install(REL::VariantID a_vtable)
			{
				REL::Relocation<std::uintptr_t> vtbl{ a_vtable };
				if (!vtbl.address()) {
					return;
				}
				OriginalProcessMessage() = vtbl.write_vfunc(0x4, ProcessMessage);
				OriginalAdvanceMovie() = vtbl.write_vfunc(0x5, AdvanceMovie);
				OriginalPostDisplay() = vtbl.write_vfunc(0x6, PostDisplay);
			}
		};

		void ResetState(ProbeState& a_s)
		{
			MenuOpenProbe::Reset();
			PerkEntryProbe::ClearTallies();
			a_s.burst.Reset();
			a_s.ring.Clear();
			a_s.normalFrameMs.store(0.0, std::memory_order_relaxed);
			a_s.lastFrame = clock::time_point{};
			a_s.current = FrameRecord{};
			a_s.buckets = BucketClock{};
			for (auto& n : a_s.offThread) {
				n.store(0, std::memory_order_relaxed);
			}
		}

		void OnFrame()
		{
			auto& s = State();
			if (s.mainThread.load(std::memory_order_relaxed) == std::thread::id{}) {
				s.mainThread.store(std::this_thread::get_id(), std::memory_order_relaxed);
			}
			if (!DebugOn()) {
				ResetState(s);

				return;
			}

			const auto  now = clock::now();
			const auto  previous = std::exchange(s.lastFrame, now);
			FrameRecord frame = std::exchange(s.current, FrameRecord{});
			frame.bucketMs = s.buckets.TakeTotals();
			std::ranges::transform(s.offThread, frame.offThread.begin(), [](auto& a_n) { return a_n.exchange(0, std::memory_order_relaxed); });
			if (previous.time_since_epoch().count() == 0) {
				PerkEntryProbe::ClearTallies();

				return;
			}

			frame.frameMs = std::chrono::duration<double, std::milli>(now - previous).count();
			s.ring.Push(frame.frameMs);
			s.normalFrameMs.store(MedianFrameMs(s.ring.Snapshot()).value_or(0.0), std::memory_order_relaxed);
			MenuOpenProbe::OnFrame(frame, NowMs());
			LogSummary(s.burst.OnFrame(frame));
			if (!s.burst.IsOpen()) {
				PerkEntryProbe::ClearTallies();
			}
		}

		void Update(RE::Main* a_main, float a_delta)
		{
			OriginalUpdate()(a_main, a_delta);
			OnFrame();
		}
	}

	void LogBuildSource()
	{
		logger::info("FrameProbe: built from {} source {}", SourceStamp::kCommit, SourceStamp::kSourceHash);
	}

	void Install()
	{
		static bool installed = false;
		if (installed) {
			return;
		}
		installed = true;

		/**
		 * Main-loop per-frame update. RelocationID(35551, 36544) with the call-site
		 * offset below is the SE/AE main-update seam, verified in-game 2026-07-02: it
		 * ticks every rendered frame including while an inventory/container menu is open.
		 */
		const REL::Relocation<std::uintptr_t> hook{ REL::RelocationID(35551, 36544),
			REL::Relocate(0x11F, 0x160) };
		OriginalUpdate() = SKSE::GetTrampoline().write_call<5>(hook.address(), Update);
		logger::info("FrameProbe: installed main-update hook");

		MenuHooks<RE::InventoryMenu>::Install(RE::VTABLE_InventoryMenu[0]);
		MenuHooks<RE::ContainerMenu>::Install(RE::VTABLE_ContainerMenu[0]);
		MenuHooks<RE::BarterMenu>::Install(RE::VTABLE_BarterMenu[0]);
		MenuHooks<RE::GiftMenu>::Install(RE::VTABLE_GiftMenu[0]);
		MenuHooks<RE::CraftingMenu>::Install(RE::VTABLE_CraftingMenu[0]);
		MenuHooks<RE::MagicMenu>::Install(RE::VTABLE_MagicMenu[0]);
		logger::info("FrameProbe: hooked message/advance/display on 6 menus");

		PerkEntryProbe::Install();
		CraftingSubMenuProbe::Install();
		CraftConfirmProbe::Install();
		ContainerRebuildProbe::Install();
	}

	bool OnMainThread()
	{
		return std::this_thread::get_id() == State().mainThread.load(std::memory_order_relaxed);
	}

	double NowMs() noexcept
	{
		return std::chrono::duration<double, std::milli>(clock::now().time_since_epoch()).count();
	}

	std::optional<double> NormalFrameMs()
	{
		const auto ms = State().normalFrameMs.load(std::memory_order_relaxed);

		return ms > 0.0 ? std::optional(ms) : std::nullopt;
	}

	CreateScope::CreateScope() :
		_clock(State().buckets)
	{
		_clock.Enter(Bucket::Create, NowMs());
	}

	CreateScope::~CreateScope()
	{
		_clock.Exit(NowMs());
	}

	void NoteRefresh(const char* a_menu, std::uint32_t a_count)
	{
		if (!ShouldTime(Bucket::Outside)) {
			return;
		}
		auto& s = State();
		LogSummary(s.burst.OnRefresh(a_menu ? a_menu : "", a_count, s.ring.Snapshot()));
	}

	void NoteProcessList(std::int64_t a_totalUs, std::int64_t a_i4Us)
	{
		if (!DebugOn() || !OnMainThread()) {
			return;
		}
		auto& s = State();
		s.current.plist.Add(s.buckets.Current(), static_cast<double>(a_totalUs) / 1000.0);
		s.current.plistI4Ms += static_cast<double>(a_i4Us) / 1000.0;
	}

	void NoteListStep(ListStep a_step, std::int64_t a_nanoseconds)
	{
		if (!DebugOn() || !OnMainThread()) {
			return;
		}
		auto& s = State();
		s.current.steps.at(static_cast<std::size_t>(a_step)).Add(s.buckets.Current(), static_cast<double>(a_nanoseconds) / 1'000'000.0);
	}

	namespace detail
	{
		void NoteInvalidateListData(std::int64_t a_microseconds)
		{
			if (!ShouldTime(Bucket::Outside)) {
				return;
			}
			auto& s = State();
			s.current.invld.Add(s.buckets.Current(), static_cast<double>(a_microseconds) / 1000.0);
		}
	}
}
