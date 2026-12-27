#include "PCH.h"

#include "ListFillFix.h"

#include "CraftStepTally.h"
#include "Features.h"
#include "GameCode.h"
#include "GameInventory.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>  // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl
#include <memory>   // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl
#include <optional>
#include <span>
#include <string_view>
#include <utility>  // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl
#include <vector>   // NOLINT(readability-duplicate-include): clang-tidy 21 false positive on Linux clang-cl

namespace InventoryInjectorImproved::ListFillFix
{
	namespace
	{
		using GetterFn = RE::InventoryEntryData*(RE::InventoryChanges*, std::int32_t);
		using EntryPtr = std::unique_ptr<RE::InventoryEntryData>;

		constexpr std::array<std::uint8_t, 9> kGetterPrologue{ 0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08 };

		struct ListCalls
		{
			List           list;
			const char*    name;
			std::uint64_t  seFunction;
			std::uint64_t  aeFunction;
			std::ptrdiff_t seFirst;
			std::ptrdiff_t aeFirst;
			std::ptrdiff_t seNext;
			std::ptrdiff_t aeNext;
		};

		constexpr std::array kLists{
			ListCalls{ .list = List::Vendor, .name = "vendor", .seFunction = 50018, .aeFunction = 50962, .seFirst = 0x96, .aeFirst = 0x8A, .seNext = 0xFC, .aeNext = 0xEC },
			ListCalls{ .list = List::Container, .name = "container", .seFunction = 50227, .aeFunction = 51156, .seFirst = 0x96, .aeFirst = 0x8A, .seNext = 0xFC, .aeNext = 0xEC },
			ListCalls{ .list = List::Inventory, .name = "inventory", .seFunction = 50994, .aeFunction = 51866, .seFirst = 0x95, .aeFirst = 0xC1, .seNext = 0xF0, .aeNext = 0x11E },
		};

		struct Flags
		{
			std::array<bool, kLists.size()> installed{};
			bool                            attempted = false;
			std::atomic<bool>               blocked = false;
			std::atomic<bool>               rechecked = false;
			std::atomic<bool>               verify = false;
		};

		Flags& GetFlags()
		{
			static Flags flags;

			return flags;
		}

		REL::Relocation<GetterFn>& OriginalGetter()
		{
			static REL::Relocation<GetterFn> original;

			return original;
		}

		std::string Hex(std::span<const std::uint8_t> a_bytes)
		{
			std::string text;
			for (const auto byte : a_bytes) {
				text += std::format("{}{:02X}", text.empty() ? "" : " ", byte);
			}

			return text;
		}

		std::uintptr_t GetterAddress()
		{
			return REL::Relocation<std::uintptr_t>{ REL::RelocationID(15866, 16106) }.address();
		}

		bool GetterUnchanged()
		{
			const std::span<const std::uint8_t, kGetterPrologue.size()> prologue{ std::bit_cast<const std::uint8_t*>(GetterAddress()), kGetterPrologue.size() };
			if (std::ranges::equal(prologue, kGetterPrologue)) {
				return true;
			}
			GetFlags().blocked = true;
			logger::warn("ListFillFix: another mod changes the game's inventory lookup (starts {}, expected {}), faster vendor, container and inventory lists are off",
				Hex(prologue), Hex(kGetterPrologue));

			return false;
		}

		/**
		 * The entries are all built up front because the inventory
		 * can change while the game fills a list on a worker thread.
		 */
		struct ActiveFill
		{
			explicit ActiveFill(RE::InventoryChanges& a_changes) :
				changes(&a_changes)
			{
				InventoryWalk::GameInventory          inventory(a_changes);
				InventoryWalk::GameWalk               walk(inventory);
				const InventoryWalk::HeapContextScope heapContext;
				while (const auto answer = walk.Next()) {
					EntryPtr entry{ InventoryWalk::Build(*answer) };
					if (!entry) {
						complete = false;

						return;
					}
					entries.push_back(std::move(entry));
				}
			}

			RE::InventoryChanges* changes;
			std::vector<EntryPtr> entries;
			bool                  complete{ true };
			std::int32_t          next{ 0 };
			std::uint32_t         checked{ 0 };
			std::uint32_t         mismatches{ 0 };
		};

		std::optional<ActiveFill>& Active()
		{
			thread_local std::optional<ActiveFill> active;

			return active;
		}

		bool Same(RE::InventoryEntryData* a_mine, RE::InventoryEntryData* a_theirs)
		{
			using InventoryWalk::GameInventory;
			if (!a_mine || !a_theirs) {
				return a_mine == a_theirs;
			}

			return a_mine->object == a_theirs->object && a_mine->countDelta == a_theirs->countDelta &&
			       GameInventory::ListsOf(a_mine) == GameInventory::ListsOf(a_theirs);
		}

		void Check(ActiveFill& a_active, std::int32_t a_index, RE::InventoryEntryData* a_mine)
		{
			const EntryPtr vanilla{ OriginalGetter()(a_active.changes, a_index) };
			++a_active.checked;
			if (Same(a_mine, vanilla.get())) {
				return;
			}
			++a_active.mismatches;
			logger::warn("ListFillFix verify: index {} mismatch, {:08X} x{} against vanilla {:08X} x{}", a_index,
				a_mine ? a_mine->object->GetFormID() : 0, a_mine ? a_mine->countDelta : 0,
				vanilla ? vanilla->object->GetFormID() : 0, vanilla ? vanilla->countDelta : 0);
		}

		void Finish()
		{
			auto& active = Active();
			if (active && GetFlags().verify) {
				logger::info("ListFillFix verify: {} entries checked, {} mismatches", active->checked, active->mismatches);
			}
			active.reset();
		}

		RE::InventoryEntryData* Serve(ActiveFill& a_active, std::int32_t a_index)
		{
			const auto at = static_cast<std::size_t>(a_index);
			const bool atEnd = at >= a_active.entries.size();
			if (atEnd && !a_active.complete) {
				auto* const changes = a_active.changes;
				Active().reset();

				return OriginalGetter()(changes, a_index);
			}
			RE::InventoryEntryData* const entry = atEnd ? nullptr : a_active.entries[at].release();
			++a_active.next;
			if (GetFlags().verify) {
				Check(a_active, a_index, entry);
			}
			if (!entry) {
				Finish();
			}

			return entry;
		}

		RE::InventoryEntryData* First(RE::InventoryChanges* a_changes, std::int32_t a_index)
		{
			Active().reset();
			if (!GetFlags().rechecked.exchange(true)) {
				static_cast<void>(GetterUnchanged());
			}
			if (!a_changes || a_index != 0 || GetFlags().blocked || !Features::IsEnabled()) {
				return OriginalGetter()(a_changes, a_index);
			}
			return Serve(Active().emplace(*a_changes), a_index);
		}

		RE::InventoryEntryData* Next(RE::InventoryChanges* a_changes, std::int32_t a_index)
		{
			auto& active = Active();
			if (!active || active->changes != a_changes || active->next != a_index) {
				active.reset();

				return OriginalGetter()(a_changes, a_index);
			}

			return Serve(*active, a_index);
		}

		std::optional<std::uintptr_t> SiteFor(const ListCalls& a_list, std::string_view a_call, std::ptrdiff_t a_seOffset, std::ptrdiff_t a_aeOffset)
		{
			const REL::Relocation<std::uintptr_t> site{ REL::RelocationID(a_list.seFunction, a_list.aeFunction), REL::Relocate(a_seOffset, a_aeOffset) };
			const auto                            address = site.address();
			if (!InGameCode(address) || !InGameCode(address + 4)) {
				logger::warn("ListFillFix: the {} {} list lookup is outside the game's code, its faster list is off", a_call, a_list.name);

				return std::nullopt;
			}
			const std::span<const std::uint8_t, 5> bytes{ std::bit_cast<const std::uint8_t*>(address), 5 };
			if (DecodeCallTarget(bytes, address) != GetterAddress()) {
				logger::warn("ListFillFix: the {} {} list lookup holds {}, not the expected call, its faster list is off", a_call, a_list.name, Hex(bytes));

				return std::nullopt;
			}

			return address;
		}

		bool InstallList(const ListCalls& a_list)
		{
			const auto first = SiteFor(a_list, "first", a_list.seFirst, a_list.aeFirst);
			const auto next = SiteFor(a_list, "next", a_list.seNext, a_list.aeNext);
			if (!first || !next) {
				return false;
			}
			auto& trampoline = SKSE::GetTrampoline();
			OriginalGetter() = trampoline.write_call<5>(*first, First);
			static_cast<void>(trampoline.write_call<5>(*next, Next));
			logger::info("ListFillFix: installed for the {} list, trampoline {} of {} bytes used", a_list.name, trampoline.allocated_size(), trampoline.capacity());

			return true;
		}
	}

	void Install()
	{
		auto& flags = GetFlags();
		if (flags.attempted || REL::Module::IsVR()) {
			return;
		}
		flags.attempted = true;
		if (!GetterUnchanged()) {
			return;
		}
		for (const auto& list : kLists) {
			flags.installed.at(static_cast<std::size_t>(list.list)) = InstallList(list);
		}
	}

	bool IsInstalled(List a_list)
	{
		return GetFlags().installed.at(static_cast<std::size_t>(a_list)) && !GetFlags().blocked;
	}

	bool IsBlocked()
	{
		return GetFlags().blocked;
	}

	void SetVerify(bool a_on)
	{
		GetFlags().verify = a_on;
	}
}
