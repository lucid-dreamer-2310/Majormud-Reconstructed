#pragma once

#include "dat_store.hpp"
#include "game_methods.hpp"
#include "combat_command_methods.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace wccmmud::runtime
{

    // Live fields supplied to the recovered show_status routine.
    struct StatusCharacterView
    {
            const std::string &account;
            const std::string &givenName;
            const std::string &familyName;
            std::int16_t race;
            std::int16_t characterClass;
            std::uint8_t hairLength;
            std::uint8_t hairColor;
            std::uint8_t eyeColor;
            const std::array<std::int16_t, 6> &stats;
            std::uint16_t characterPointsRemaining;
            std::uint16_t level;
            std::uint64_t experience;
            std::int32_t maximumHitPoints;
            std::int32_t hitPoints;
            std::uint16_t maximumMana;
            std::int16_t currentMana;
            std::int32_t copper;
            const std::vector<std::int32_t> &inventory;
            const std::vector<std::int32_t> &wornItems;
            std::int32_t weapon;
            const PlayerRecord *nativeState = nullptr;
    };

    // Owns the compatibility-view backing fields while referring to the live
    // native record. Consumers must not renumber its inventory slots.
    struct NativeStatusView
    {
            explicit NativeStatusView(const PlayerRecord &player);
            StatusCharacterView view() const;
            const PlayerRecord &player;
            std::string account, first, last;
            std::array<std::int16_t, 6> stats;
            std::vector<std::int32_t> inventory, worn;
    };

    void refreshNativePlayer(const DatStore &data, PlayerRecord &player, std::uint8_t mode = 1);
    void refreshNativeClassTitle(const DatStore &data, PlayerRecord &player);

    PlayerRecord buildRuntimePlayer(const DatStore &data, const StatusCharacterView &character);

    struct InitialResources
    {
            std::uint16_t maximumHitPoints;
            std::int16_t hitPoints;
            std::uint16_t maximumMana;
            std::int16_t currentMana;
    };

    // Run the recovered calculate_secondary_stats mode-0 creation path against
    // the same race/class/item adapter used by the live status display.
    std::optional<InitialResources> initialResources(const DatStore &data, const StatusCharacterView &character);

    // Base melee critical chance from the recovered player stat and dynamic
    // ability calculations. Weapon-energy and encumbrance bonuses are applied by
    // move_player_to_fighter and are not included here.
    std::optional<std::int32_t> baseMeleeCriticalChance(const DatStore &data, const StatusCharacterView &character);

    // Resolve the recovered ATTACK/PUNCH/KICK/JUMPKICK wrappers and ability gates.
    std::optional<AttackCommandState> selectMeleeAttack(const DatStore &data, const StatusCharacterView &character,
                                                        std::int32_t command);

    // Uses move_player_to_fighter, including native weapon messages, abilities,
    // energy calculation, encumbrance and critical bonuses.
    FighterView buildPlayerFighter(const DatStore &data, const StatusCharacterView &character, std::uint32_t map,
                                   std::uint32_t room, const AttackCommandState &attack, RandomSource &random,
                                   std::int8_t requestedMode = -1, MessageCache *sharedMessages = nullptr);

    bool runtimeWeaponTooFast(const DatStore &data, PlayerRecord &player, AttackCommandState &attack,
                              RandomSource &random, MessageCache *sharedMessages = nullptr);

    // Returns the native WGSERVER output, including its control wrappers. The
    // transport caller converts those wrappers to printable ANSI before sending.
    std::string renderStatusRaw(const DatStore &data, const StatusCharacterView &character,
                                PlayerRecord *updatedPlayer = nullptr);

    std::string renderUserDescriptionRaw(const DatStore &data, const StatusCharacterView &character,
                                         MessageCache *sharedMessages = nullptr, std::uint8_t diagnosticMode = 0,
                                         PlayerRecord *updatedPlayer = nullptr,
                                         std::function<void(std::string_view, int)> textSink = {},
                                         std::function<void(std::string_view, std::string_view, int)> errorSink = {});

} // namespace wccmmud::runtime
