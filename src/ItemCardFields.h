#pragma once

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace RE
{
	class InventoryEntryData;
	struct ItemCard;
}

namespace InventoryInjectorImproved
{
	/**
	 * An empty optional is a field the game
	 * leaves off the card for that item type.
	 */
	struct ItemCardFields
	{
		std::int32_t                type{ 0 };
		std::int32_t                count{ 0 };
		std::int32_t                value{ 0 };
		double                      weight{ 0.0 };
		bool                        stolen{ false };
		std::optional<std::int32_t> armor;
		std::optional<std::int32_t> damage;
		std::optional<std::int32_t> warmth;
		std::optional<bool>         poisoned;
		std::optional<bool>         hasEffects;
	};

	[[nodiscard]] inline std::int32_t RoundRating(float a_rating)
	{
		const auto whole = static_cast<std::int32_t>(a_rating);

		return a_rating - static_cast<float>(whole) >= 0.5F ? whole + 1 : whole;
	}

	[[nodiscard]] inline std::string DescribeMismatch(const ItemCardFields& a_mine, const ItemCardFields& a_game)
	{
		std::string text;
		const auto  compare = [&text](std::string_view a_name, const auto& a_left, const auto& a_right) {
			if (a_left == a_right) {
				return;
			}
			const auto show = [](const auto& a_value) { return a_value ? std::format("{}", static_cast<double>(*a_value)) : std::string{ "none" }; };
			text += std::format("{}{} {} against {}", text.empty() ? "" : ", ", a_name, show(a_left), show(a_right));
		};
		compare("type", std::optional{ a_mine.type }, std::optional{ a_game.type });
		compare("count", std::optional{ a_mine.count }, std::optional{ a_game.count });
		compare("value", std::optional{ a_mine.value }, std::optional{ a_game.value });
		compare("weight", std::optional{ a_mine.weight }, std::optional{ a_game.weight });
		compare("stolen", std::optional{ a_mine.stolen }, std::optional{ a_game.stolen });
		compare("armor", a_mine.armor, a_game.armor);
		compare("damage", a_mine.damage, a_game.damage);
		compare("warmth", a_mine.warmth, a_game.warmth);
		compare("poisoned", a_mine.poisoned, a_game.poisoned);
		compare("effects", a_mine.hasEffects, a_game.hasEffects);

		return text;
	}

	/**
	 * Needs an entry that has an object.
	 */
	[[nodiscard]] ItemCardFields ReadItemCardFields(RE::InventoryEntryData& a_entry, RE::ItemCard& a_card, bool a_ignoreOwner);
}
