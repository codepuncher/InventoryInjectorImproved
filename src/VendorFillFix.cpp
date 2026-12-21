#include "PCH.h"

#include "VendorFillFix.h"

#include "CraftStepTally.h"
#include "Features.h"
#include "GameInventory.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

namespace InventoryInjectorImproved::VendorFillFix
{
	namespace
	{
		using GetterFn = RE::InventoryEntryData*(RE::InventoryChanges*, std::int32_t);
		using EntryPtr = std::unique_ptr<RE::InventoryEntryData>;

		constexpr std::array<std::uint8_t, 9> kGetterPrologue{ 0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08 };

		struct Flags
		{
			bool installed = false;
			bool blocked = false;
			bool rechecked = false;
			bool verify = false;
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
			logger::warn("VendorFillFix: another mod changes the game's inventory lookup (starts {}, expected {}), Faster vendor purchases is off",
				Hex(prologue), Hex(kGetterPrologue));

			return false;
		}

		struct ActiveWalk
		{
			explicit ActiveWalk(RE::InventoryChanges& a_changes) :
				changes(&a_changes),
				inventory(std::make_unique<InventoryWalk::GameInventory>(a_changes)),
				walk(*inventory)
			{}

			RE::InventoryChanges*                         changes;
			std::unique_ptr<InventoryWalk::GameInventory> inventory;
			InventoryWalk::GameWalk                       walk;
			std::int32_t                                  next{ 0 };
			std::uint32_t                                 checked{ 0 };
			std::uint32_t                                 mismatches{ 0 };
		};

		std::optional<ActiveWalk>& Active()
		{
			static std::optional<ActiveWalk> active;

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

		void Check(ActiveWalk& a_active, std::int32_t a_index, RE::InventoryEntryData* a_mine)
		{
			const EntryPtr vanilla{ OriginalGetter()(a_active.changes, a_index) };
			++a_active.checked;
			if (Same(a_mine, vanilla.get())) {
				return;
			}
			++a_active.mismatches;
			logger::warn("VendorFillFix verify: index {} mismatch, {:08X} x{} against vanilla {:08X} x{}", a_index,
				a_mine ? a_mine->object->GetFormID() : 0, a_mine ? a_mine->countDelta : 0,
				vanilla ? vanilla->object->GetFormID() : 0, vanilla ? vanilla->countDelta : 0);
		}

		void Finish()
		{
			auto& active = Active();
			if (active && GetFlags().verify) {
				logger::info("VendorFillFix verify: {} entries checked, {} mismatches", active->checked, active->mismatches);
			}
			active.reset();
		}

		RE::InventoryEntryData* Serve(ActiveWalk& a_active, std::int32_t a_index)
		{
			RE::InventoryEntryData* entry = nullptr;
			bool                    built = true;
			{
				const InventoryWalk::HeapContextScope heapContext;
				const auto                            answer = a_active.walk.Next();
				if (answer) {
					entry = InventoryWalk::Build(*answer);
					built = entry != nullptr;
				}
			}
			++a_active.next;
			if (!built) {
				auto* const changes = a_active.changes;
				Active().reset();

				return OriginalGetter()(changes, a_index);
			}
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
			if (!std::exchange(GetFlags().rechecked, true)) {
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

		std::optional<std::uintptr_t> SiteFor(std::string_view a_name, std::ptrdiff_t a_seOffset, std::ptrdiff_t a_aeOffset, std::uintptr_t a_getter)
		{
			const REL::Relocation<std::uintptr_t>  site{ REL::RelocationID(50018, 50962), REL::Relocate(a_seOffset, a_aeOffset) };
			const auto                             address = site.address();
			const std::span<const std::uint8_t, 5> bytes{ std::bit_cast<const std::uint8_t*>(address), 5 };
			if (DecodeCallTarget(bytes, address) != a_getter) {
				logger::warn("VendorFillFix: the {} vendor list lookup holds {}, not the expected call, Faster vendor purchases is off", a_name, Hex(bytes));

				return std::nullopt;
			}

			return address;
		}
	}

	void Install()
	{
		if (GetFlags().installed || REL::Module::IsVR()) {
			return;
		}
		if (!GetterUnchanged()) {
			return;
		}
		const auto getter = GetterAddress();
		const auto first = SiteFor("first", 0x96, 0x8A, getter);
		const auto next = SiteFor("next", 0xFC, 0xEC, getter);
		if (!first || !next) {
			return;
		}
		auto& trampoline = SKSE::GetTrampoline();
		OriginalGetter() = trampoline.write_call<5>(*first, First);
		static_cast<void>(trampoline.write_call<5>(*next, Next));
		GetFlags().installed = true;
		logger::info("VendorFillFix: installed, trampoline {} of {} bytes used", trampoline.allocated_size(), trampoline.capacity());
	}

	bool IsInstalled()
	{
		return GetFlags().installed && !GetFlags().blocked;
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
