#include "PCH.h"

#include "MenuOpenProbe.h"

#include "FrameProbe.h"
#include "MenuOpenTimeline.h"

#include <map>
#include <mutex>
#include <string>
#include <string_view>

namespace InventoryInjectorImproved::MenuOpenProbe
{
	namespace
	{
		struct ProbeState
		{
			std::mutex                                        mutex;
			MenuOpenTimeline                                  timeline;
			std::map<std::string, std::uint32_t, std::less<>> opens;
		};

		ProbeState& State()
		{
			static ProbeState state;

			return state;
		}

		bool IsCovered(std::string_view a_menu)
		{
			return a_menu == RE::InventoryMenu::MENU_NAME || a_menu == RE::ContainerMenu::MENU_NAME || a_menu == RE::BarterMenu::MENU_NAME;
		}

		bool ShouldTrack()
		{
			return spdlog::should_log(spdlog::level::debug);
		}

		void LogSummary(const std::optional<MenuOpenSummary>& a_summary)
		{
			if (!a_summary) {
				return;
			}
			for (const auto& line : FormatMenuOpen(*a_summary)) {
				logger::debug("{}", line);
			}
		}

		void Begin(std::string_view a_menu)
		{
			LogSummary(State().timeline.Begin(a_menu, FrameProbe::NowMs(), FrameProbe::NormalFrameMs()));
		}

		template <class Menu>
		struct CreateHook
		{
			static RE::UI::Create_t*& Original()
			{
				static RE::UI::Create_t* original = nullptr;

				return original;
			}

			static RE::IMenu* Create()
			{
				if (!ShouldTrack()) {
					return Original()();
				}
				{
					const std::scoped_lock lock{ State().mutex };
					Begin(Menu::MENU_NAME);
				}
				if (FrameProbe::OnMainThread()) {
					const FrameProbe::CreateScope scope;

					return Original()();
				}
				const auto  start = OffThreadStart();
				auto* const menu = Original()();
				NoteOffThread(Bucket::Create, start);

				return menu;
			}

			static void Install(RE::UI& a_ui)
			{
				const auto it = a_ui.menuMap.find(Menu::MENU_NAME);
				if (it == a_ui.menuMap.end() || !it->second.create) {
					logger::warn("MenuOpenProbe: {} is not registered, its creation is not timed", Menu::MENU_NAME);

					return;
				}
				Original() = it->second.create;
				it->second.create = Create;
			}
		};

		class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event,
				[[maybe_unused]] RE::BSTEventSource<RE::MenuOpenCloseEvent>*    a_source) override
			{
				if (!a_event || !IsCovered(a_event->menuName.c_str())) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const std::string_view menu{ a_event->menuName.c_str() };
				auto&                  s = State();
				const std::scoped_lock lock{ s.mutex };
				if (!a_event->opening) {
					s.timeline.Closed(menu);

					return RE::BSEventNotifyControl::kContinue;
				}
				const auto number = ++s.opens[std::string(menu)];
				if (!ShouldTrack()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (!s.timeline.IsTracking(menu)) {
					Begin(menu);
				}
				s.timeline.Opened(number, FrameProbe::NowMs());

				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void Install()
	{
		auto* const ui = RE::UI::GetSingleton();
		if (!ui) {
			logger::warn("MenuOpenProbe: UI unavailable, menu opens are not timed");

			return;
		}
		CreateHook<RE::InventoryMenu>::Install(*ui);
		CreateHook<RE::ContainerMenu>::Install(*ui);
		CreateHook<RE::BarterMenu>::Install(*ui);
		static MenuSink menuSink;
		ui->AddEventSink<RE::MenuOpenCloseEvent>(&menuSink);
		logger::info("MenuOpenProbe: timing inventory, container and vendor menu opens");
	}

	void OnFrame(const FrameRecord& a_frame, double a_nowMs)
	{
		const std::scoped_lock lock{ State().mutex };
		LogSummary(State().timeline.OnFrame(a_frame, a_nowMs));
	}

	void Reset()
	{
		const std::scoped_lock lock{ State().mutex };
		State().timeline.Reset();
	}

	std::optional<double> OffThreadStart()
	{
		if (!ShouldTrack() || FrameProbe::OnMainThread()) {
			return std::nullopt;
		}

		return FrameProbe::NowMs();
	}

	void NoteOffThread(Bucket a_bucket, std::optional<double> a_startMs)
	{
		if (!a_startMs) {
			return;
		}
		const auto             ms = FrameProbe::NowMs() - *a_startMs;
		const std::scoped_lock lock{ State().mutex };
		State().timeline.NoteOffThread(a_bucket, *a_startMs, ms);
	}
}
