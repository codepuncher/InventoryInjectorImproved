#include "PCH.h"

#include "ListStepProbe.h"

#include "FrameProbe.h"
#include "PerkEntryProbe.h"

#include <algorithm>
#include <span>
#include <vector>

namespace InventoryInjectorImproved::ListStepProbe
{
	namespace
	{
		constexpr const char* kMarker = "_i5_list_step_probe";

		bool InvokeOriginal(RE::GFxValue& a_original, RE::GFxFunctionHandler::Params& a_params)
		{
			const std::span<RE::GFxValue> args{ a_params.args, a_params.argCount };
			std::vector<RE::GFxValue>     callArgs;
			callArgs.reserve(1 + args.size());
			callArgs.push_back(*a_params.thisPtr);
			callArgs.insert(callArgs.end(), args.begin(), args.end());
			if (a_original.Invoke("call", a_params.retVal, callArgs.data(), callArgs.size())) {
				return true;
			}
			logger::warn("ListStepProbe: original invoke failed");

			return false;
		}

		void TimedInvoke(RE::GFxValue& a_original, RE::GFxFunctionHandler::Params& a_params, ListStep a_step)
		{
			if (!spdlog::should_log(spdlog::level::debug)) {
				InvokeOriginal(a_original, a_params);

				return;
			}
			const auto t0 = std::chrono::steady_clock::now();
			InvokeOriginal(a_original, a_params);
			const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count();
			FrameProbe::NoteListStep(a_step, ns);
		}

		class StepTimer : public RE::GFxFunctionHandler
		{
		public:
			StepTimer(RE::GFxValue a_original, ListStep a_step) :
				_original(std::move(a_original)), _step(a_step)
			{}

			void Call(Params& a_params) override
			{
				if (_step != ListStep::RequestItemInfo) {
					TimedInvoke(_original, a_params, _step);

					return;
				}
				const PerkEntryProbe::RequestScope scope;
				TimedInvoke(_original, a_params, _step);
			}

		private:
			RE::GFxValue _original;
			ListStep     _step;
		};

		bool IsMarked(RE::GFxValue& a_object, const char* a_member)
		{
			const auto   name = std::format("{}{}", kMarker, a_member);
			RE::GFxValue marker;

			return a_object.GetMember(name.c_str(), &marker) && marker.IsBool() && marker.GetBool();
		}

		void Mark(RE::GFxValue& a_object, const char* a_member)
		{
			const auto   name = std::format("{}{}", kMarker, a_member);
			RE::GFxValue done;
			done.SetBoolean(true);
			if (!a_object.SetMember(name.c_str(), done)) {
				logger::warn("ListStepProbe: failed to mark {}", a_member);
			}
		}

		void Wrap(RE::GFxMovie& a_movie, RE::GFxValue& a_object, const char* a_member, ListStep a_step)
		{
			if (IsMarked(a_object, a_member)) {
				return;
			}
			RE::GFxValue original;
			if (!a_object.GetMember(a_member, &original) || !original.IsObject()) {
				logger::warn("ListStepProbe: {} not found", a_member);
				Mark(a_object, a_member);

				return;
			}
			auto         handler = RE::make_gptr<StepTimer>(std::move(original), a_step);
			RE::GFxValue hook;
			a_movie.CreateFunction(&hook, handler.get());
			if (!a_object.SetMember(a_member, hook)) {
				logger::warn("ListStepProbe: failed to replace {}", a_member);

				return;
			}
			Mark(a_object, a_member);
			logger::debug("ListStepProbe: wrapped {} as {}", a_member, kListStepNames.at(static_cast<std::size_t>(a_step)));
		}

		void WrapSteps(RE::GFxMovie& a_movie, RE::GFxValue& a_itemList)
		{
			Wrap(a_movie, a_itemList, "UpdateList", ListStep::UpdateList);
			RE::GFxValue processors;
			if (!a_itemList.GetMember("_dataProcessors", &processors) || !processors.IsArray()) {
				return;
			}
			const auto count = (std::min)(static_cast<std::size_t>(processors.GetArraySize()), kListProcSteps);
			for (std::size_t i = 0; i < count; ++i) {
				RE::GFxValue processor;
				if (!processors.GetElement(static_cast<std::uint32_t>(i), &processor) || !processor.IsObject()) {
					continue;
				}
				Wrap(a_movie, processor, "processList", static_cast<ListStep>(static_cast<std::size_t>(ListStep::Proc0) + i));
				if (i != 0) {
					continue;
				}
				Wrap(a_movie, processor, "_requestItemInfo", ListStep::RequestItemInfo);
				Wrap(a_movie, processor, "updateItemInfo", ListStep::ItemInfoCallback);
				Wrap(a_movie, processor, "processEntry", ListStep::ProcessEntry);
			}
		}

		class InvalidateTimer : public RE::GFxFunctionHandler
		{
		public:
			explicit InvalidateTimer(RE::GFxValue a_original) :
				_original(std::move(a_original))
			{}

			void Call(Params& a_params) override
			{
				if (spdlog::should_log(spdlog::level::debug)) {
					WrapSteps(*a_params.movie, *a_params.thisPtr);
				}
				TimedInvoke(_original, a_params, ListStep::InvalidateData);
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
		if (!a_view->GetVariable(&itemList, "_level0.Menu_mc.inventoryLists.itemList")) {
			return;
		}
		if (IsMarked(itemList, "InvalidateData")) {
			return;
		}
		RE::GFxValue original;
		if (!itemList.GetMember("InvalidateData", &original) || !original.IsObject()) {
			logger::warn("ListStepProbe: itemList.InvalidateData not found");

			return;
		}
		auto         handler = RE::make_gptr<InvalidateTimer>(std::move(original));
		RE::GFxValue hook;
		a_view->CreateFunction(&hook, handler.get());
		if (!itemList.SetMember("InvalidateData", hook)) {
			logger::warn("ListStepProbe: failed to replace itemList.InvalidateData");

			return;
		}
		Mark(itemList, "InvalidateData");
		logger::info("ListStepProbe: installed on itemList.InvalidateData");
	}
}
