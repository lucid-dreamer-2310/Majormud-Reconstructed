#include "monster_autocombat_methods.hpp"

namespace wccmmud
{

    // 0044cc65. A self-target in the monster slot ends upkeep spells rather than
    // attacking. The player slot takes precedence when both targets are set.
    void dispatch_monster_autocombat(int user, MonsterRecord &monster, const AutocombatState &combat,
                                     SpellRecords &spells, MonsterAutocombatRuntime &runtime)
    {
        const auto &target = combat.users[static_cast<std::size_t>(user)];
        if (target.targetUser != -1)
        {
            runtime.attackMonsterUser(monster.number, target.targetUser);
            return;
        }
        if (target.targetMonster == 0xffff)
        {
            return;
        }
        if (static_cast<std::uint32_t>(target.targetMonster) != monster.number)
        {
            runtime.attackMonsterMonster(monster.number, static_cast<std::uint32_t>(target.targetMonster));
            return;
        }

        monster.flagsAt128 &= ~1u;
        for (std::size_t slot = 0; slot < 5; ++slot)
        {
            const auto spellId = monster.activeSpells[slot];
            if (spellId == 0)
            {
                continue;
            }
            const auto *spell = spells.get_spell_data(spellId);
            if (!spell)
            {
                monster.dirty = 1;
                monster.activeSpells[slot] = 0;
                monster.activeSpellValues[slot] = 0;
                monster.activeSpellRounds[slot] = 0;
                continue;
            }
            for (std::size_t ability = 0; ability < 10; ++ability)
            {
                if (spell->abilityIds[ability] != 6)
                {
                    continue;
                }
                perform_spell_termination_monster_upkeep(&monster, spell, monster.activeSpellValues[slot]);
                monster.dirty = 1;
                monster.activeSpells[slot] = 0;
                monster.activeSpellValues[slot] = 0;
                monster.activeSpellRounds[slot] = 0;
                // Native keeps scanning the spell's remaining ability IDs. If
                // another ID 6 appears, upkeep runs again with the cleared value.
            }
        }
    }

} // namespace wccmmud
