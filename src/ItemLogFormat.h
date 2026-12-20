#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace InventoryInjectorImproved::ItemLogFormat
{
	struct EntryCounts
	{
		std::size_t changes = 0;
		std::size_t base = 0;
	};

	[[nodiscard]] inline std::string Counts(EntryCounts a_counts)
	{
		return std::format("{} changed + {} base entries", a_counts.changes, a_counts.base);
	}

	[[nodiscard]] inline std::string Ref(std::string_view a_name, std::uint32_t a_formID)
	{
		return std::format("{} [{:08X}]", a_name.empty() ? "unnamed" : a_name, a_formID);
	}

	[[nodiscard]] inline std::string MenuOpen(std::string_view a_menu, std::string_view a_target, EntryCounts a_counts)
	{
		return std::format("item log: {} opened for {}, {}", a_menu, a_target, Counts(a_counts));
	}

	[[nodiscard]] inline std::string MerchantChest(std::string_view a_chest, EntryCounts a_counts)
	{
		return std::format("item log: merchant chest {}, {}", a_chest, Counts(a_counts));
	}

	[[nodiscard]] inline std::string Move(std::uint32_t a_action, std::int32_t a_count, std::string_view a_item,
		std::string_view a_from, std::string_view a_to)
	{
		return std::format("item log: action {}: {}x {} from {} to {}", a_action, a_count, a_item, a_from, a_to);
	}

	[[nodiscard]] inline std::string Load(std::string_view a_save, std::string_view a_cell, EntryCounts a_player)
	{
		return std::format("item log: loaded save {} in {}, player has {}", a_save.empty() ? "unknown" : a_save, a_cell, Counts(a_player));
	}

	[[nodiscard]] inline std::string ListSizes(std::size_t a_rows, EntryCounts a_player)
	{
		return std::format(" | {} rows, player has {}", a_rows, Counts(a_player));
	}
}
