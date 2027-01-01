#include "PCH.h"

#include "ItemCardRequests.h"

#include "Features.h"
#include "ItemCardFields.h"
#include "WornConditionHook.h"

#include <atomic>
#include <memory>  // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl
#include <optional>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>  // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl

namespace InventoryInjectorImproved::ItemCardRequests
{
	namespace
	{
		constexpr const char* kListMarker = "_i5_item_card_list";
		constexpr const char* kProcessorMarker = "_i5_item_card_pass";

		bool InvokeOriginal(RE::GFxValue& a_original, RE::GFxFunctionHandler::Params& a_params)
		{
			const std::span<RE::GFxValue> args{ a_params.args, a_params.argCount };
			std::vector<RE::GFxValue>     callArgs;
			callArgs.reserve(1 + args.size());
			callArgs.push_back(*a_params.thisPtr);
			callArgs.insert(callArgs.end(), args.begin(), args.end());

			return a_original.Invoke("call", a_params.retVal, callArgs.data(), callArgs.size());
		}

		bool IsMarked(RE::GFxValue& a_object, const char* a_marker)
		{
			RE::GFxValue marker;

			return a_object.GetMember(a_marker, &marker) && marker.IsBool() && marker.GetBool();
		}

		void Mark(RE::GFxValue& a_object, const char* a_marker)
		{
			RE::GFxValue done;
			done.SetBoolean(true);
			if (!a_object.SetMember(a_marker, done)) {
				logger::warn("ItemCardRequests: failed to set {}", a_marker);
			}
		}

		std::atomic<bool>& VerifyFlag()
		{
			static std::atomic<bool> on{ false };

			return on;
		}

		struct Pass
		{
			RE::ItemList* list{ nullptr };
			RE::ItemCard* card{ nullptr };
			bool          isContainer{ false };
			std::uint32_t checked{ 0 };
			std::uint32_t mismatches{ 0 };
		};

		template <class Menu>
		std::optional<Pass> PassFor(RE::UI& a_ui, const RE::GFxMovie* a_movie)
		{
			const auto menu = a_ui.GetMenu<Menu>();
			if (!menu || menu->uiMovie.get() != a_movie) {
				return std::nullopt;
			}
			const auto& data = menu->GetRuntimeData();
			if (!data.itemList || !data.itemCard) {
				return std::nullopt;
			}

			return Pass{ .list = data.itemList, .card = data.itemCard, .isContainer = std::is_same_v<Menu, RE::ContainerMenu> };
		}

		Pass BeginPass(const RE::GFxMovie* a_movie)
		{
			auto* const ui = RE::UI::GetSingleton();
			if (!ui || !Features::IsEnabled() || REL::Module::IsVR()) {
				return {};
			}
			if (const auto pass = PassFor<RE::ContainerMenu>(*ui, a_movie)) {
				return *pass;
			}
			if (const auto pass = PassFor<RE::InventoryMenu>(*ui, a_movie)) {
				return *pass;
			}

			return PassFor<RE::BarterMenu>(*ui, a_movie).value_or(Pass{});
		}

		class PassHandler : public RE::GFxFunctionHandler
		{
		public:
			PassHandler(RE::GFxValue a_original, std::shared_ptr<Pass> a_pass) :
				_original(std::move(a_original)),
				_pass(std::move(a_pass))
			{}

			void Call(Params& a_params) override
			{
				const WornConditionHook::PassScope scope;
				*_pass = BeginPass(a_params.movie);
				if (!InvokeOriginal(_original, a_params)) {
					logger::warn("ItemCardRequests: original processList invoke failed");
				}
				if (_pass->checked > 0) {
					logger::info("ItemCardRequests verify: {} items checked, {} mismatches", _pass->checked, _pass->mismatches);
				}
				*_pass = {};
			}

		private:
			RE::GFxValue          _original;
			std::shared_ptr<Pass> _pass;
		};

		RE::ItemList::Item* FindItem(const RE::ItemList& a_list, const RE::GFxValue& a_index)
		{
			if (a_list.updatePending || !a_index.IsNumber()) {
				return nullptr;
			}
			const auto index = a_index.GetNumber();
			if (index < 0.0 || index >= static_cast<double>(a_list.items.size())) {
				return nullptr;
			}
			auto* const item = a_list.items[static_cast<std::uint32_t>(index)];

			return item && item->data.objDesc && item->data.objDesc->object ? item : nullptr;
		}

		bool IsContainerRow(RE::ItemList::Item& a_item)
		{
			constexpr std::uint32_t kContainerCategories = 0xFFC00;
			RE::GFxValue            flag;
			if (!a_item.obj.GetMember("filterFlag", &flag) || !flag.IsNumber()) {
				return false;
			}

			return (static_cast<std::uint32_t>(flag.GetNumber()) & kContainerCategories) != 0;
		}

		RE::GFxValue MakeCard(RE::GFxMovie& a_movie, const ItemCardFields& a_fields)
		{
			RE::GFxValue card;
			a_movie.CreateObject(&card);
			const auto set = [&card](const char* a_name, const RE::GFxValue& a_value) {
				if (!card.SetMember(a_name, a_value)) {
					logger::warn("ItemCardRequests: failed to set {}", a_name);
				}
			};
			const auto setNumber = [&set](const char* a_name, const std::optional<std::int32_t>& a_value) {
				if (a_value) {
					set(a_name, static_cast<double>(*a_value));
				}
			};
			setNumber("type", a_fields.type);
			setNumber("count", a_fields.count);
			setNumber("value", a_fields.value);
			set("weight", a_fields.weight);
			set("stolen", a_fields.stolen);
			setNumber("armor", a_fields.armor);
			setNumber("damage", a_fields.damage);
			setNumber("warmth", a_fields.warmth);
			if (a_fields.poisoned) {
				set("poisoned", *a_fields.poisoned);
			}
			if (a_fields.hasEffects) {
				set("effects", *a_fields.hasEffects ? "1" : "");
			}

			return card;
		}

		std::optional<double> NumberIn(const RE::GFxValue& a_card, const char* a_name)
		{
			RE::GFxValue value;
			if (!a_card.GetMember(a_name, &value) || !value.IsNumber()) {
				return std::nullopt;
			}

			return value.GetNumber();
		}

		std::optional<std::int32_t> WholeIn(const RE::GFxValue& a_card, const char* a_name)
		{
			const auto number = NumberIn(a_card, a_name);

			return number ? std::optional{ static_cast<std::int32_t>(*number) } : std::nullopt;
		}

		std::optional<bool> FlagIn(const RE::GFxValue& a_card, const char* a_name)
		{
			RE::GFxValue value;
			if (!a_card.GetMember(a_name, &value) || !value.IsBool()) {
				return std::nullopt;
			}

			return value.GetBool();
		}

		bool HasText(const RE::GFxValue& a_card, const char* a_name)
		{
			RE::GFxValue value;

			return a_card.GetMember(a_name, &value) && value.IsString() && *value.GetString() != '\0';
		}

		ItemCardFields ReadGameCard(const RE::GFxValue& a_card, bool a_readEffects)
		{
			return {
				.type = WholeIn(a_card, "type").value_or(-1),
				.count = WholeIn(a_card, "count").value_or(-1),
				.value = WholeIn(a_card, "value").value_or(-1),
				.weight = NumberIn(a_card, "weight").value_or(-1.0),
				.stolen = FlagIn(a_card, "stolen").value_or(false),
				.armor = WholeIn(a_card, "armor"),
				.damage = WholeIn(a_card, "damage"),
				.warmth = WholeIn(a_card, "warmth"),
				.poisoned = FlagIn(a_card, "poisoned"),
				.hasEffects = a_readEffects ? std::optional{ HasText(a_card, "effects") } : std::nullopt,
			};
		}

		class RequestHandler : public RE::GFxFunctionHandler
		{
		public:
			RequestHandler(RE::GFxValue a_original, std::shared_ptr<Pass> a_pass) :
				_original(std::move(a_original)),
				_pass(std::move(a_pass))
			{}

			void Call(Params& a_params) override
			{
				const std::span<RE::GFxValue> args{ a_params.args, a_params.argCount };
				if (!_pass->list || args.size() < 2 || !args[0].IsObject()) {
					RequestFromGame(a_params);

					return;
				}
				auto* const item = FindItem(*_pass->list, args[1]);
				if (!item) {
					RequestFromGame(a_params);

					return;
				}
				auto&      entry = *item->data.objDesc;
				const auto fields = ReadItemCardFields(entry, *_pass->card, _pass->isContainer && IsContainerRow(*item));
				if (VerifyFlag()) {
					RequestFromGame(a_params);
					Check(args[0], entry, fields);

					return;
				}
				const auto card = MakeCard(*a_params.movie, fields);
				if (!args[0].Invoke("updateItemInfo", nullptr, &card, 1)) {
					RequestFromGame(a_params);
				}
			}

		private:
			void RequestFromGame(Params& a_params)
			{
				if (!InvokeOriginal(_original, a_params)) {
					logger::warn("ItemCardRequests: original _requestItemInfo invoke failed");
				}
			}

			void Check(const RE::GFxValue& a_processor, const RE::InventoryEntryData& a_entry, const ItemCardFields& a_fields)
			{
				++_pass->checked;
				RE::GFxValue card;
				if (!a_processor.GetMember("_itemInfo", &card) || !card.IsObject()) {
					++_pass->mismatches;
					logger::warn("ItemCardRequests verify: {:08X} has no game card", a_entry.object->GetFormID());

					return;
				}
				const auto mismatch = DescribeMismatch(a_fields, ReadGameCard(card, a_fields.hasEffects.has_value()));
				if (mismatch.empty()) {
					return;
				}
				++_pass->mismatches;
				logger::warn("ItemCardRequests verify: {:08X} {}", a_entry.object->GetFormID(), mismatch);
			}

			RE::GFxValue          _original;
			std::shared_ptr<Pass> _pass;
		};

		bool Replace(RE::GFxMovie& a_movie, RE::GFxValue& a_processor, const char* a_name, RE::GFxFunctionHandler& a_handler)
		{
			RE::GFxValue hook;
			a_movie.CreateFunction(&hook, &a_handler);
			if (a_processor.SetMember(a_name, hook)) {
				return true;
			}
			logger::warn("ItemCardRequests: failed to replace {}", a_name);

			return false;
		}

		bool FindItemCardProcessor(RE::GFxValue& a_processors, RE::GFxValue& a_out)
		{
			const std::uint32_t count = a_processors.GetArraySize();
			for (std::uint32_t i = 0; i < count; ++i) {
				RE::GFxValue processor;
				if (!a_processors.GetElement(i, &processor) || !processor.IsObject()) {
					continue;
				}
				RE::GFxValue request;
				if (processor.GetMember("_requestItemInfo", &request) && request.IsObject()) {
					a_out = std::move(processor);

					return true;
				}
			}

			return false;
		}

		void WrapItemCardProcessor(RE::GFxMovie& a_movie, RE::GFxValue& a_itemList)
		{
			RE::GFxValue processors;
			if (!a_itemList.GetMember("_dataProcessors", &processors) || !processors.IsArray()) {
				return;
			}
			RE::GFxValue processor;
			if (!FindItemCardProcessor(processors, processor) || IsMarked(processor, kProcessorMarker)) {
				return;
			}
			RE::GFxValue original;
			if (!processor.GetMember("processList", &original) || !original.IsObject()) {
				logger::warn("ItemCardRequests: processList not found");
				Mark(processor, kProcessorMarker);

				return;
			}
			RE::GFxValue request;
			if (!processor.GetMember("_requestItemInfo", &request)) {
				return;
			}
			const auto pass = std::make_shared<Pass>();
			const auto passHandler = RE::make_gptr<PassHandler>(std::move(original), pass);
			if (!Replace(a_movie, processor, "processList", *passHandler)) {
				return;
			}
			Mark(processor, kProcessorMarker);
			const auto requestHandler = RE::make_gptr<RequestHandler>(std::move(request), pass);
			if (!Replace(a_movie, processor, "_requestItemInfo", *requestHandler)) {
				return;
			}
			logger::info("ItemCardRequests: installed on item card processList");
		}

		class InvalidateHandler : public RE::GFxFunctionHandler
		{
		public:
			explicit InvalidateHandler(RE::GFxValue a_original) :
				_original(std::move(a_original))
			{}

			void Call(Params& a_params) override
			{
				WrapItemCardProcessor(*a_params.movie, *a_params.thisPtr);
				if (!InvokeOriginal(_original, a_params)) {
					logger::warn("ItemCardRequests: original InvalidateData invoke failed");
				}
			}

		private:
			RE::GFxValue _original;
		};
	}

	void Install(RE::GFxMovieView* a_view)
	{
		if (!a_view) {
			return;
		}
		RE::GFxValue itemList;
		if (!a_view->GetVariable(&itemList, "_level0.Menu_mc.inventoryLists.itemList") || IsMarked(itemList, kListMarker)) {
			return;
		}
		RE::GFxValue original;
		if (!itemList.GetMember("InvalidateData", &original) || !original.IsObject()) {
			logger::warn("ItemCardRequests: itemList.InvalidateData not found");

			return;
		}
		auto         handler = RE::make_gptr<InvalidateHandler>(std::move(original));
		RE::GFxValue hook;
		a_view->CreateFunction(&hook, handler.get());
		if (!itemList.SetMember("InvalidateData", hook)) {
			logger::warn("ItemCardRequests: failed to replace itemList.InvalidateData");

			return;
		}
		Mark(itemList, kListMarker);
	}

	void SetVerify(bool a_on)
	{
		VerifyFlag() = a_on;
	}
}
