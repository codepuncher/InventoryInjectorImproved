#include "PCH.h"

#include "ItemLogProbe.h"

#include "ItemLogFormat.h"

#include <atomic>
#include <iterator>
#include <mutex>

namespace InventoryInjectorImproved::ItemLogProbe
{
	namespace
	{
		struct State
		{
			std::atomic<std::uint32_t> action{ 0 };
			std::string                saveName;
			RE::FormID                 merchantChest = 0;
			std::string                merchantName;
			std::mutex                 mutex;
		};

		State& GetState()
		{
			static State state;

			return state;
		}

		bool ShouldLog()
		{
			return spdlog::should_log(spdlog::level::debug);
		}

		ItemLogFormat::EntryCounts CountEntries(RE::TESObjectREFR* a_ref)
		{
			ItemLogFormat::EntryCounts counts;
			if (!a_ref) {
				return counts;
			}
			if (const auto* changes = a_ref->GetInventoryChanges(true); changes && changes->entryList) {
				counts.changes = static_cast<std::size_t>(std::ranges::distance(*changes->entryList));
			}
			if (const auto* container = a_ref->GetContainer()) {
				counts.base = container->numContainerObjects;
			}

			return counts;
		}

		std::string NameRef(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return "none";
			}

			return ItemLogFormat::Ref(a_ref->GetDisplayFullName(), a_ref->GetFormID());
		}

		std::string MerchantLabel(RE::FormID a_formID)
		{
			const std::scoped_lock lock{ GetState().mutex };
			if (a_formID == 0 || a_formID != GetState().merchantChest) {
				return {};
			}

			return std::format("merchant chest of {}", GetState().merchantName);
		}

		std::string Label(RE::FormID a_formID)
		{
			if (a_formID == 0) {
				return "none";
			}
			if (a_formID == RE::PlayerCharacter::GetSingleton()->GetFormID()) {
				return "player";
			}
			if (auto merchant = MerchantLabel(a_formID); !merchant.empty()) {
				return merchant;
			}
			auto* const ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_formID);
			if (!ref) {
				return std::format("[{:08X}]", a_formID);
			}

			return NameRef(ref);
		}

		RE::NiPointer<RE::TESObjectREFR> MenuTarget(std::string_view a_menu)
		{
			if (a_menu == RE::BarterMenu::MENU_NAME) {
				return RE::TESObjectREFR::LookupByHandle(RE::BarterMenu::GetTargetRefHandle());
			}
			if (a_menu == RE::ContainerMenu::MENU_NAME) {
				return RE::TESObjectREFR::LookupByHandle(RE::ContainerMenu::GetTargetRefHandle());
			}
			if (a_menu == RE::GiftMenu::MENU_NAME) {
				auto receiver = RE::TESObjectREFR::LookupByHandle(RE::GiftMenu::GetReceiverRefHandle());
				if (receiver && !receiver->IsPlayerRef()) {
					return receiver;
				}

				return RE::TESObjectREFR::LookupByHandle(RE::GiftMenu::GetGifterRefHandle());
			}

			return {};
		}

		std::string Where(RE::PlayerCharacter* a_player, RE::TESObjectCELL* a_cell)
		{
			if (!a_cell) {
				return "no cell";
			}
			const std::string_view cellName{ a_cell->GetName() };
			const auto* const      world = cellName.empty() ? a_player->GetWorldspace() : nullptr;
			if (world) {
				return ItemLogFormat::Ref(world->GetName(), world->GetFormID());
			}

			return ItemLogFormat::Ref(cellName, a_cell->GetFormID());
		}

		void NoteMerchant(RE::TESObjectREFR* a_target)
		{
			auto* const actor = a_target ? a_target->As<RE::Actor>() : nullptr;
			const auto* faction = actor ? actor->GetVendorFaction() : nullptr;
			auto* const chest = faction ? faction->vendorData.merchantContainer : nullptr;
			const auto  chestID = chest ? chest->GetFormID() : RE::FormID{ 0 };
			auto        name = NameRef(a_target);
			{
				const std::scoped_lock lock{ GetState().mutex };
				GetState().merchantChest = chestID;
				GetState().merchantName = std::move(name);
			}
			if (!chest) {
				return;
			}
			logger::debug("{}", ItemLogFormat::MerchantChest(NameRef(chest), CountEntries(chest)));
		}

		class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event,
				[[maybe_unused]] RE::BSTEventSource<RE::MenuOpenCloseEvent>*    a_source) override
			{
				if (!a_event || !a_event->opening || !ShouldLog()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const std::string_view menu{ a_event->menuName.c_str() };
				if (menu != RE::BarterMenu::MENU_NAME && menu != RE::ContainerMenu::MENU_NAME && menu != RE::GiftMenu::MENU_NAME) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const auto target = MenuTarget(menu);
				logger::debug("{}", ItemLogFormat::MenuOpen(menu, NameRef(target.get()), CountEntries(target.get())));
				if (menu == RE::BarterMenu::MENU_NAME) {
					NoteMerchant(target.get());
				}

				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class ContainerSink : public RE::BSTEventSink<RE::TESContainerChangedEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event,
				[[maybe_unused]] RE::BSTEventSource<RE::TESContainerChangedEvent>*    a_source) override
			{
				if (!a_event || !ShouldLog()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const auto* const item = RE::TESForm::LookupByID(a_event->baseObj);
				const auto        itemName = ItemLogFormat::Ref(item ? item->GetName() : "", a_event->baseObj);
				logger::debug("{}", ItemLogFormat::Move(++GetState().action, a_event->itemCount, itemName,
										Label(a_event->oldContainer), Label(a_event->newContainer)));

				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void Install()
	{
		static MenuSink      menuSink;
		static ContainerSink containerSink;
		auto* const          ui = RE::UI::GetSingleton();
		auto* const          events = RE::ScriptEventSourceHolder::GetSingleton();
		if (!ui || !events) {
			logger::warn("ItemLogProbe: event sources unavailable, no item log");

			return;
		}
		ui->AddEventSink<RE::MenuOpenCloseEvent>(&menuSink);
		events->AddEventSink<RE::TESContainerChangedEvent>(&containerSink);
		logger::info("ItemLogProbe: logging menu targets and item moves");
	}

	void NotePreLoad(std::string_view a_save)
	{
		const std::scoped_lock lock{ GetState().mutex };
		GetState().saveName = a_save.substr(0, a_save.find('\0'));
	}

	void NotePostLoad()
	{
		std::string save;
		{
			const std::scoped_lock lock{ GetState().mutex };
			GetState().action = 0;
			GetState().merchantChest = 0;
			save = GetState().saveName;
		}
		auto* const player = RE::PlayerCharacter::GetSingleton();
		auto* const cell = player ? player->GetParentCell() : nullptr;
		logger::info("{}", ItemLogFormat::Load(save, Where(player, cell), CountEntries(player)));
	}

	void NoteNewGame()
	{
		const std::scoped_lock lock{ GetState().mutex };
		GetState().action = 0;
		GetState().merchantChest = 0;
		GetState().saveName.clear();
	}

	std::string ListSizes(const RE::ItemList* a_list)
	{
		return ItemLogFormat::ListSizes(a_list ? a_list->items.size() : 0, CountEntries(RE::PlayerCharacter::GetSingleton()));
	}
}
