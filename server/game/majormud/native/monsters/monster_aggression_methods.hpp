#pragma once

#include "monster_autocombat_methods.hpp"
#include "target_filter_methods.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace wccmmud
{

    class MonsterAggressionRuntime : public GameSessions,
                                     public PlayerRecords,
                                     public RoomRecords,
                                     public MonsterRecords,
                                     public SpellRecords,
                                     public ItemRecords,
                                     public RandomSource,
                                     public MonsterAutocombatRuntime
    {
        public:
            virtual MonsterRecord *getMonsterForUpdate(std::uint32_t number) = 0;
            virtual int findUserByName(std::string_view name, bool exact) = 0;
            virtual bool checkMonsterConfusion(MonsterRecord &monster) = 0;
            virtual void moveMonster(std::uint32_t number, int direction, int targetUser, bool option) = 0;

            // Verified children, reached through default virtuals so a check can record them.
            virtual bool aggressionCanTarget(PlayerRecord *player, std::uint32_t room, std::uint32_t map,
                                             MonsterRecord &monster);
            virtual int aggressionTravelDirection(std::uint32_t destination, std::uint32_t room, std::uint32_t map);
            virtual bool aggressionInsideAutocombat(int user, const AutocombatState &combat);
            virtual bool aggressionCombattingUser(int user, int target, const AutocombatState &combat);
            virtual bool aggressionCombattingMonster(int user, int monster, const AutocombatState &combat);
            virtual void aggressionDispatchAutocombat(int user, MonsterRecord &monster, const AutocombatState &combat);
    };

    // Recovered semantic name for FUN_00423863.
    void update_monster_aggression(const std::vector<std::uint8_t> &shuffledUsers, AutocombatState &combat,
                                   MonsterAggressionRuntime &runtime);

} // namespace wccmmud
