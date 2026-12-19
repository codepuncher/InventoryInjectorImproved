#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace InventoryInjectorImproved::InventoryWalk
{
	enum class Lists : std::uint8_t
	{
		None,
		One,
		AllFront,
		StackableBack,
	};

	template <class Object, class Entry, class List>
	struct Answer
	{
		std::int32_t index{ 0 };
		Object       object{};
		std::int32_t count{ 0 };
		bool         withListHead{ false };
		Lists        lists{ Lists::None };
		Entry        entry{};
		List         list{};
	};

	/**
	 * Mirrors the game's indexed inventory lookup (SE 15866 / AE 16106) for
	 * the indices 0, 1, 2 and so on, visiting each object once. Next() gives
	 * the lookup's answer for the next index, or nullopt where it returns null.
	 */
	template <class Inventory>
	class Walk
	{
	public:
		using Object = Inventory::Object;
		using Entry = Inventory::Entry;
		using List = Inventory::List;
		using Result = Answer<Object, Entry, List>;

		explicit Walk(Inventory& a_inventory) :
			_inventory(&a_inventory),
			_baseObjects(a_inventory.UniqueBaseObjects())
		{}

		[[nodiscard]] std::optional<Result> Next()
		{
			while (!_done) {
				if (!_pending.empty()) {
					if (_pending.front().index != _next) {
						return Finish();
					}
					Result result = _pending.front();
					_pending.pop_front();
					++_next;

					return result;
				}
				if (_index > _next || !VisitNextObject()) {
					return Finish();
				}
			}

			return std::nullopt;
		}

	private:
		std::optional<Result> Finish()
		{
			while (VisitNextObject()) {}
			_pending.clear();
			_done = true;

			return std::nullopt;
		}

		bool VisitNextObject()
		{
			if (_baseAt < _baseObjects.size()) {
				VisitBase(_baseObjects[_baseAt++]);

				return true;
			}
			if (!_changesRead) {
				_changes = _inventory->Entries();
				_changesRead = true;
			}
			if (_changeAt < _changes.size()) {
				VisitChange(_changes[_changeAt++]);

				return true;
			}

			return false;
		}

		void Offer(const Result& a_result)
		{
			if (a_result.index <= _offered) {
				return;
			}
			_offered = a_result.index;
			_pending.push_back(a_result);
		}

		void VisitBase(Object a_object)
		{
			if (_inventory->IsLeveledList(a_object)) {
				return;
			}
			const std::int32_t base = _inventory->BaseCount(a_object);
			const Entry        entry = _inventory->FirstEntry(a_object);
			if (!entry) {
				Offer({ .index = _index, .object = a_object, .count = base < 0 ? -base : base });
				++_index;

				return;
			}
			const std::int32_t delta = _inventory->CountDelta(entry);
			if (base <= 0 || delta + base <= 0 || FirstListLeveled(entry)) {
				return;
			}
			const std::int32_t n = _inventory->Normalize(entry);
			const auto         lists = _inventory->ListsOf(entry);
			std::int32_t       nonStackableTotal = 0;
			bool               anyLeveled = false;
			for (const List list : lists) {
				if (!_inventory->IsStackable(list)) {
					nonStackableTotal += _inventory->CountOf(list);
				}
				anyLeveled = anyLeveled || _inventory->IsLeveled(list);
			}
			const bool         hasPlain = nonStackableTotal < delta + base && (!anyLeveled || delta <= base);
			const std::int32_t plainCount = delta - nonStackableTotal + base;
			if (n == 0) {
				Offer({
					.index = _index,
					.object = a_object,
					.count = plainCount,
					.lists = _inventory->CopiesAllLists(entry) ? Lists::AllFront : Lists::None,
					.entry = entry,
				});
				_index += hasPlain ? 1 : 0;

				return;
			}
			std::int32_t k = 0;
			for (const List list : lists) {
				if (k == n) {
					break;
				}
				if (_inventory->IsStackable(list)) {
					continue;
				}
				const std::int32_t listCount = _inventory->CountOf(list);
				Offer({
					.index = _index + k,
					.object = a_object,
					.count = listCount <= base + delta ? listCount : base + delta,
					.withListHead = true,
					.lists = Lists::One,
					.entry = entry,
					.list = list,
				});
				++k;
			}
			_index += n;
			if (!hasPlain) {
				return;
			}
			Offer({ .index = _index, .object = a_object, .count = plainCount, .lists = Lists::StackableBack, .entry = entry });
			++_index;
		}

		void VisitChange(Entry a_entry)
		{
			const Object       object = _inventory->ObjectOf(a_entry);
			const bool         hasBase = _inventory->HasBaseContainer();
			const std::int32_t base = hasBase ? _inventory->BaseCount(object) : 0;
			const std::int32_t delta = _inventory->CountDelta(a_entry);
			if (delta <= 0 && base >= 0) {
				return;
			}
			if (!FirstListLeveled(a_entry) && base >= 0 && hasBase && _inventory->InBase(object)) {
				return;
			}
			std::int32_t positiveTotal = 0;
			for (const List list : _inventory->ListsOf(a_entry)) {
				const std::int32_t listCount = _inventory->CountOf(list);
				if (!_inventory->IsStackable(list) && listCount > 0) {
					positiveTotal += listCount;
				}
			}
			std::int32_t n = 0;
			if (!_inventory->ListsOf(a_entry).empty()) {
				n = _inventory->Normalize(a_entry);
				std::int32_t k = 0;
				for (const List list : _inventory->ListsOf(a_entry)) {
					if (k == n) {
						break;
					}
					const std::int32_t listCount = _inventory->CountOf(list);
					if (_inventory->IsStackable(list) || listCount <= 0) {
						continue;
					}
					Offer({
						.index = _index + k,
						.object = object,
						.count = listCount,
						.withListHead = true,
						.lists = Lists::One,
						.entry = a_entry,
						.list = list,
					});
					++k;
				}
			}
			if (delta < positiveTotal) {
				++_index;

				return;
			}
			_index += n;
			if (delta == positiveTotal) {
				return;
			}
			Offer({
				.index = _index,
				.object = object,
				.count = delta - positiveTotal,
				.withListHead = true,
				.lists = Lists::StackableBack,
				.entry = a_entry,
			});
			++_index;
		}

		bool FirstListLeveled(Entry a_entry)
		{
			const auto lists = _inventory->ListsOf(a_entry);

			return !lists.empty() && _inventory->IsLeveled(lists.front());
		}

		Inventory*          _inventory;
		std::vector<Object> _baseObjects;
		std::vector<Entry>  _changes;
		std::deque<Result>  _pending;
		std::size_t         _baseAt{ 0 };
		std::size_t         _changeAt{ 0 };
		std::int32_t        _index{ 0 };
		std::int32_t        _next{ 0 };
		std::int32_t        _offered{ -1 };
		bool                _changesRead{ false };
		bool                _done{ false };
	};
}
