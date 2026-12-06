#include "PCH.h"

#include "ItemCardPass.h"

#include "WornConditionHook.h"

#include <span>
#include <utility>
#include <vector>

namespace InventoryInjectorImproved::ItemCardPass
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
				logger::warn("ItemCardPass: failed to set {}", a_marker);
			}
		}

		class PassHandler : public RE::GFxFunctionHandler
		{
		public:
			explicit PassHandler(RE::GFxValue a_original) :
				_original(std::move(a_original))
			{}

			void Call(Params& a_params) override
			{
				const WornConditionHook::PassScope scope;
				if (!InvokeOriginal(_original, a_params)) {
					logger::warn("ItemCardPass: original processList invoke failed");
				}
			}

		private:
			RE::GFxValue _original;
		};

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
				logger::warn("ItemCardPass: processList not found");
				Mark(processor, kProcessorMarker);

				return;
			}
			auto         handler = RE::make_gptr<PassHandler>(std::move(original));
			RE::GFxValue hook;
			a_movie.CreateFunction(&hook, handler.get());
			if (!processor.SetMember("processList", hook)) {
				logger::warn("ItemCardPass: failed to replace processList");

				return;
			}
			Mark(processor, kProcessorMarker);
			logger::info("ItemCardPass: installed on item card processList");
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
					logger::warn("ItemCardPass: original InvalidateData invoke failed");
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
			logger::warn("ItemCardPass: itemList.InvalidateData not found");

			return;
		}
		auto         handler = RE::make_gptr<InvalidateHandler>(std::move(original));
		RE::GFxValue hook;
		a_view->CreateFunction(&hook, handler.get());
		if (!itemList.SetMember("InvalidateData", hook)) {
			logger::warn("ItemCardPass: failed to replace itemList.InvalidateData");

			return;
		}
		Mark(itemList, kListMarker);
	}
}
