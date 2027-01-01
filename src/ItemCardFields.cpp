#include "PCH.h"

#include "ItemCardFields.h"

namespace InventoryInjectorImproved
{
	namespace
	{
		enum class CardType : std::int32_t
		{
			None = 0,
			Armor = 1,
			Weapon = 2,
			Misc = 3,
			Book = 4,
			Food = 5,
			Potion = 6,
			Ingredient = 8,
			Key = 9,
			SoulGem = 12,
		};

		bool IsOwnedByPlayer(RE::InventoryEntryData& a_entry)
		{
			using func_t = bool(RE::InventoryEntryData*, RE::Actor*, bool);
			static const REL::Relocation<func_t> func{ REL::RelocationID(15781, 16019) };

			return func(&a_entry, RE::PlayerCharacter::GetSingleton(), true);
		}

		RE::AlchemyItem* PoisonOn(RE::InventoryEntryData& a_entry)
		{
			using func_t = RE::AlchemyItem*(RE::InventoryEntryData*);
			static const REL::Relocation<func_t> func{ REL::RelocationID(15761, 15999) };

			return func(&a_entry);
		}

		RE::EnchantmentItem* EnchantmentOn(RE::InventoryEntryData& a_entry)
		{
			using func_t = RE::EnchantmentItem*(RE::TESBoundObject*, RE::ExtraDataList*);
			static const REL::Relocation<func_t> func{ REL::RelocationID(14411, 14563) };
			auto* const                          lists = a_entry.extraLists;

			return func(a_entry.object, lists && !lists->empty() ? lists->front() : nullptr);
		}

		bool IsSurvivalModeOn()
		{
			using func_t = bool();
			static const REL::Relocation<func_t> func{ REL::RelocationID(52058, 52944) };

			return func();
		}

		float WarmthOf(RE::TESBoundObject* a_object)
		{
			using func_t = float(RE::TESBoundObject*);
			static const REL::Relocation<func_t> func{ REL::RelocationID(25833, 26393) };

			return func(a_object);
		}

		void AppendEnchantmentText(RE::ItemCard& a_card, RE::EnchantmentItem* a_enchantment, RE::BSString& a_text)
		{
			using func_t = void(RE::ItemCard*, RE::EnchantmentItem*, RE::BSString*);
			static const REL::Relocation<func_t> func{ REL::RelocationID(51022, 51900) };
			func(&a_card, a_enchantment, &a_text);
		}

		void ResolveSurvivalTags(RE::BSString& a_text)
		{
			using func_t = void(RE::BSString*);
			static const REL::Relocation<func_t> func{ REL::RelocationID(51023, 51901) };
			func(&a_text);
		}

		bool HasEffectsText(RE::InventoryEntryData& a_entry, RE::ItemCard& a_card, RE::TESDescription& a_description, bool a_resolveTags)
		{
			RE::BSString text;
			a_description.GetDescription(text, a_entry.object);
			if (a_resolveTags) {
				ResolveSurvivalTags(text);
			}
			if (!text.empty()) {
				return true;
			}
			auto* const enchantment = EnchantmentOn(a_entry);
			if (!enchantment) {
				return false;
			}
			AppendEnchantmentText(a_card, enchantment, text);
			ResolveSurvivalTags(text);

			return !text.empty();
		}

		CardType TypeOf(RE::TESBoundObject& a_object)
		{
			switch (a_object.GetFormType()) {
			case RE::FormType::Armor:
				return CardType::Armor;
			case RE::FormType::Weapon:
			case RE::FormType::Ammo:
				return CardType::Weapon;
			case RE::FormType::Light:
			case RE::FormType::Misc:
				return CardType::Misc;
			case RE::FormType::Book:
				return a_object.As<RE::TESObjectBOOK>()->TeachesSpell() ? CardType::Potion : CardType::Book;
			case RE::FormType::Scroll:
				return a_object.As<RE::ScrollItem>()->IsFood() ? CardType::Food : CardType::Potion;
			case RE::FormType::AlchemyItem:
				return a_object.As<RE::AlchemyItem>()->IsFood() ? CardType::Food : CardType::Potion;
			case RE::FormType::Ingredient:
				return CardType::Ingredient;
			case RE::FormType::KeyMaster:
				return CardType::Key;
			case RE::FormType::SoulGem:
				return CardType::SoulGem;
			default:
				return CardType::None;
			}
		}

		void ReadArmor(RE::InventoryEntryData& a_entry, RE::ItemCard& a_card, ItemCardFields& a_fields)
		{
			auto& armor = *a_entry.object->As<RE::TESObjectARMO>();
			a_fields.armor = RoundRating(RE::PlayerCharacter::GetSingleton()->GetArmorValue(&a_entry));
			a_fields.hasEffects = HasEffectsText(a_entry, a_card, armor, true);
			if (IsSurvivalModeOn()) {
				a_fields.warmth = RoundRating(WarmthOf(a_entry.object));
			}
		}

		void ReadWeapon(RE::InventoryEntryData& a_entry, RE::ItemCard& a_card, ItemCardFields& a_fields)
		{
			auto& weapon = *a_entry.object->As<RE::TESObjectWEAP>();
			a_fields.damage = RoundRating(RE::PlayerCharacter::GetSingleton()->GetDamage(&a_entry));
			a_fields.poisoned = PoisonOn(a_entry) != nullptr;
			a_fields.hasEffects = HasEffectsText(a_entry, a_card, weapon, false);
		}

		void ReadAmmo(RE::InventoryEntryData& a_entry, RE::ItemCard& a_card, ItemCardFields& a_fields)
		{
			auto& ammo = *a_entry.object->As<RE::TESAmmo>();
			a_fields.damage = RoundRating(RE::PlayerCharacter::GetSingleton()->GetDamage(&a_entry));
			a_fields.hasEffects = HasEffectsText(a_entry, a_card, *ammo.AsDescriptionForm(), false);
		}
	}

	ItemCardFields ReadItemCardFields(RE::InventoryEntryData& a_entry, RE::ItemCard& a_card, bool a_ignoreOwner)
	{
		ItemCardFields fields{
			.type = static_cast<std::int32_t>(TypeOf(*a_entry.object)),
			.count = a_entry.countDelta,
			.value = a_entry.GetValue(),
			.weight = std::max<float>(a_entry.object->GetWeight(), 0.0F),
			.stolen = !a_ignoreOwner && !IsOwnedByPlayer(a_entry),
		};
		switch (a_entry.object->GetFormType()) {
		case RE::FormType::Armor:
			ReadArmor(a_entry, a_card, fields);
			break;
		case RE::FormType::Weapon:
			ReadWeapon(a_entry, a_card, fields);
			break;
		case RE::FormType::Ammo:
			ReadAmmo(a_entry, a_card, fields);
			break;
		default:
			break;
		}

		return fields;
	}
}
