#pragma once

#include "character_methods.hpp"
#include "game_methods.hpp"
#include "command_methods.hpp"

namespace wccmmud
{

    struct EquipmentUseState
    {
            std::uint8_t spellTooPowerful = 0; // DLL 0047d53c; not reset by spell-only check
            // Globals 00482d18..20; init routine sets 100, 68, 0 in this DLL.
            std::array<std::uint32_t, 3> category9Weapons{100, 68, 0};
    };

    std::uint8_t get_legal_level(std::int32_t score);
    std::int32_t get_armour_rating(PlayerRecord *player, std::int32_t &damageResistance, ItemRecords &items,
                                   UserAbilities &abilities);
    bool user_can_use_spell(const PlayerRecord *player, const SpellRecord *spell, ClassRecords &classes,
                            SpellRecords &spells, EquipmentUseState &state, BufferedGameOutput &output);
    bool user_can_use(const PlayerRecord *player, const ItemRecord *item, PlayerRecords &players, SpellRecords &spells,
                      RaceRecords &races, ClassRecords &classes, ItemRecords &items, EquipmentUseState &state,
                      BufferedGameOutput &output);

    // Named original child-call boundary for controlled root comparisons.
    // Production callers use the concrete spellbook methods via the null default.
    class EquipmentAbilitySpellCallbacks
    {
        public:
            virtual ~EquipmentAbilitySpellCallbacks() = default;
            virtual void add(int user, std::int32_t spell) = 0;
            virtual void purge(PlayerRecord &player, std::int32_t spell) = 0;
    };

    void equip_apply_item_abilities(int user, PlayerRecord *player, const ItemRecord *item, PlayerRecords &players,
                                    EquipmentAbilitySpellCallbacks *callbacks = nullptr);
    void unequip_apply_item_abilities(int user, PlayerRecord *player, const ItemRecord *item,
                                      EquipmentAbilitySpellCallbacks *callbacks = nullptr);

    // Named original child-call boundary (user_can_use) for controlled root comparisons; production callers pass null
    // and reach user_can_use directly.
    class WornItemEligibility
    {
        public:
            virtual ~WornItemEligibility() = default;
            virtual bool userCanUse(const PlayerRecord &player, const ItemRecord &item) = 0;
    };

    // Requires a valid player. Missing initial item lookups clear the slot;
    // missing repeat lookups are an invalid backend state (the DLL dereferences).
    void update_allowed_worn_items(PlayerRecord &player, int user, PlayerRecords &players, SpellRecords &spells,
                                   RaceRecords &races, ClassRecords &classes, ItemRecords &items,
                                   EquipmentUseState &state, BufferedGameOutput &output,
                                   WornItemEligibility *eligibility = nullptr);

    class WearArmourRuntime : public RoomBroadcast, public PlayerRecords, public ItemRecords
    {
        public:
            virtual ItemRecord *findWearableInventoryItem(int user, const char *query, std::int32_t &uses,
                                                          std::int32_t &matchedWords, std::uint8_t &slot,
                                                          std::int32_t &matchCount, std::uint32_t flags) = 0;
            virtual bool userCanUse(const PlayerRecord &player, const ItemRecord &item) = 0;
            virtual bool isInsideAutocombat(int user) const = 0;
            virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
            virtual void killAutocombat(int user, bool clampEnergy) = 0;
            virtual void calculateSecondaryStats(int user, std::int32_t mode) = 0;
    };

    std::uint8_t wear_armour(int user, const char *query, ItemRecord *suppliedItem, MultipleOptions &options,
                             WearArmourRuntime &runtime);

    class RemoveArmourRuntime : public RoomBroadcast
    {
        public:
            virtual ItemRecord *findWornInventoryItem(int user, const char *query, std::int32_t &uses,
                                                      std::int32_t &matchedWords, std::uint8_t &slot,
                                                      std::int32_t &matchCount, std::uint32_t flags) = 0;
            virtual void readyWeapon(int user, const char *query, ItemRecord *item) = 0;
            virtual bool isInsideAutocombat(int user) const = 0;
            virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
            virtual void killAutocombat(int user, bool clampEnergy) = 0;
            virtual void calculateSecondaryStats(int user, std::int32_t mode) = 0;
    };

    void remove_armour(int user, const char *query, bool force, PlayerRecords &players, ItemRecords &items,
                       MultipleOptions &options, RemoveArmourRuntime &runtime);

    class ReadyWeaponRuntime : public RoomBroadcast
    {
        public:
            virtual ItemRecord *findInventoryItem(int user, const char *query, std::int32_t &uses,
                                                  std::uint8_t &firstScratch, std::uint8_t &secondScratch,
                                                  std::uint32_t &matchState, std::uint32_t flags) = 0;
            virtual bool userCanUse(const PlayerRecord &player, const ItemRecord &item) = 0;
            virtual bool isInsideAutocombat(int user) const = 0;
            virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
            virtual void killAutocombat(int user, bool clampEnergy) = 0;
            virtual bool isWeaponTooFast(PlayerRecord &player) = 0;
            virtual void calculateSecondaryStats(int user, std::int32_t mode) = 0;
    };

    std::uint8_t ready_weapon(int user, const char *query, ItemRecord *suppliedItem, PlayerRecords &players,
                              ItemRecords &items, MultipleOptions &options, ReadyWeaponRuntime &runtime);

} // namespace wccmmud
