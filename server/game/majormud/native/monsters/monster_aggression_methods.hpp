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
};

// Recovered semantic name for FUN_00423863.
void update_monster_aggression(const std::vector<std::uint8_t> &shuffledUsers, AutocombatState &combat,
                               MonsterAggressionRuntime &runtime);

} // namespace wccmmud
