#pragma once

#include "spell_effect_methods.hpp"

namespace wccmmud
{

    class MonsterAutocombatRuntime
    {
        public:
            virtual ~MonsterAutocombatRuntime() = default;
            virtual void attackMonsterUser(std::uint32_t monsterNumber, int user) = 0;
            virtual void attackMonsterMonster(std::uint32_t attackerNumber, std::uint32_t defenderNumber) = 0;
    };

    // Recovered name for FUN_0044cc65, called by the monster combat scheduler.
    void dispatch_monster_autocombat(int user, MonsterRecord &monster, const AutocombatState &combat,
                                     SpellRecords &spells, MonsterAutocombatRuntime &runtime);

} // namespace wccmmud
