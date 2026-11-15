#include "target_filter_methods.hpp"

#include "equipment_methods.hpp"

#include <algorithm>
#include <string>
#include <string_view>

namespace wccmmud
{

    // 0043e3db. The legacy function name is retained for existing callers.
    // This scans ten negate-spell DWORDs per worn item, not ordinary abilities.
    // A null player returns true; the weapon-hand slot is not searched.
    bool worn_item_has_ability(const PlayerRecord *player, std::uint16_t spellNumber, ItemRecords &items)
    {
        if (!player)
        {
            return true;
        }
        for (const auto itemNumber : player->wornItems)
        {
            if (itemNumber == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(itemNumber);
            if (!item)
            {
                continue;
            }
            for (std::size_t slot = 0; slot < 10; ++slot)
            {
                const auto *entry = item->unknown36c + slot * 4;
                const auto negatedSpell =
                    static_cast<std::uint32_t>(entry[0]) | (static_cast<std::uint32_t>(entry[1]) << 8) |
                    (static_cast<std::uint32_t>(entry[2]) << 16) | (static_cast<std::uint32_t>(entry[3]) << 24);
                if (negatedSpell == static_cast<std::uint32_t>(spellNumber))
                {
                    return true;
                }
            }
        }
        return false;
    }

    // 00429ceb. Monster ability 158 contains the matching item ability value. A
    // monster without this restriction accepts every weapon, including no weapon.
    bool monster_accepts_weapon_attack(const PlayerRecord &attacker, const MonsterRecord *monster,
                                       const KnownMonsterRecord *known, MonsterRecords &monsters, SpellRecords &spells,
                                       ItemRecords &items)
    {
        const auto restriction = get_monster_ability_value(0x9e, 0, monster, known, monsters, spells, items);
        if (restriction == 0)
        {
            return true;
        }
        if (attacker.weaponHand == 0)
        {
            return false;
        }
        return restriction == get_item_ability_value(0x9e, attacker.weaponHand, nullptr, items);
    }

    // 00429d40. Spell ability 158 uses the same matching value as the monster's
    // restriction. Missing ability 158 on the monster means unrestricted.
    bool monster_accepts_spell_attack(const MonsterRecord *monster, const KnownMonsterRecord *known,
                                      const SpellRecord *spell, MonsterRecords &monsters, SpellRecords &spells,
                                      ItemRecords &items)
    {
        const auto restriction = get_monster_ability_value(0x9e, 0, monster, known, monsters, spells, items);
        return restriction == 0 || restriction == get_spell_ability_value(0x9e, 0, spell, spells);
    }

    // 004237de. Ability 57 lets a monster target players blocked by movement state
    // or by the relevant player flag, except when player flag 0x40 is also set.
    bool monster_can_target_player(const PlayerRecord *player, std::uint32_t room, std::uint32_t map,
                                   const MonsterRecord &monster, MonsterRecords &monsters, SpellRecords &spells,
                                   ItemRecords &items)
    {
        if (!player || player->roomNumber != room || player->mapNumber != map)
        {
            return false;
        }
        const auto hasOverride = [&]
        { return monster_has_ability(0x39, 0, monster, nullptr, monsters, spells, items); };
        if (player->movementBlockAt5F6 != 0)
        {
            return hasOverride();
        }
        if ((player->flagsAt6F4 & 0x0004u) == 0)
        {
            return true;
        }
        if ((player->flagsAt6F4 & 0x0040u) != 0)
        {
            return false;
        }
        return hasOverride();
    }

    // 0046c417. A target who is already hostile to the attacker or has reached
    // legal category 5 bypasses the configured level-range restriction.
    bool hostile_player_target_allowed(const PlayerRecord &attacker, const PlayerRecord &target, int attackerUser,
                                       int targetUser, std::int32_t maximumLevelDifference,
                                       const EvilEntry *evilEntries)
    {
        if (maximumLevelDifference == -1 || attacker.level < 4 || target.level < 4)
        {
            return false;
        }
        if (already_evil(targetUser, attackerUser, evilEntries) != 0)
        {
            return true;
        }
        if (get_legal_level(target.legalScore) == 5)
        {
            return true;
        }
        const auto difference = static_cast<std::int32_t>(attacker.level) - static_cast<std::int32_t>(target.level);
        return difference <= maximumLevelDifference && -difference <= maximumLevelDifference;
    }

    namespace
    {

        bool same_party(const PlayerRecord &caster, const PlayerRecord &target, int casterUser, int targetUser)
        {
            if (caster.followingUserAt6AA == targetUser || target.followingUserAt6AA == casterUser)
            {
                return true;
            }
            for (const auto member : caster.groupMembersAt6AE)
            {
                if (member == targetUser)
                {
                    return true;
                }
            }
            return false;
        }

        std::string_view record_string(const char *text, std::size_t capacity)
        {
            std::size_t length = 0;
            while (length < capacity && text[length] != '\0')
            {
                ++length;
            }
            return {text, length};
        }

        void append_resist_message(const PlayerRecord &target, BufferedGameOutput &output)
        {
            output.append("\x1b[[\x1b[1;36m| \b \b \b \b]");
            // The second native PRF formats the name and suffix in one call.
            output.append(std::string(record_string(target.name, sizeof(target.name))) + " resists your spell!\r");
        }

        bool resistance_succeeds(const SpellRecord &spell, const PlayerRecord &target, int maximum,
                                 TargetValidationRuntime &runtime)
        {
            if (worn_item_has_ability(&target, spell.number, runtime))
            {
                return true;
            }
            const auto resistanceType = spell.resistanceTypeAtC6;
            if (resistanceType != 2 && (resistanceType != 1 || !user_has_ability(0x33, -1, &target, runtime, runtime,
                                                                                 runtime, runtime, runtime)))
            {
                return false;
            }
            // 0042602f / 0043f484: roll before reading the unsigned resistance word.
            const auto roll = runtime.genrdn(1, 100);
            const auto threshold = std::min<int>(target.magicResistanceCopy / 2, maximum);
            return roll <= threshold;
        }

    } // namespace

    // 0043ef24. Hostile-target restrictions are skipped for type-three spells
    // unless ability 52 is present. Target types 9/12 exclude party members while
    // 10/13 select the caster or party members.
    bool is_valid_target(const SpellRecord *spell, const PlayerRecord *caster, const PlayerRecord *target,
                         int casterUser, int targetUser, bool *givesEvil, TargetValidationRuntime &runtime)
    {
        if (!spell || !caster || !target || !givesEvil)
        {
            return false;
        }

        *givesEvil = target->legalScore < 40 && runtime.shouldGiveEvil(casterUser, targetUser);
        if (target->roomNumber != caster->roomNumber || target->mapNumber != caster->mapNumber)
        {
            return false;
        }

        bool applyHostileGate = spell->typeAtC4 != 3;
        if (!applyHostileGate)
        {
            for (const auto ability : spell->abilityIds)
            {
                if (ability == 0x34)
                {
                    applyHostileGate = true;
                    break;
                }
            }
        }
        if (applyHostileGate &&
            !hostile_player_target_allowed(*caster, *target, casterUser, targetUser,
                                           runtime.maximumHostileLevelDifference(), runtime.evilEntries()))
        {
            // 0043efd7/0043efde MOVSX/SUB/JB accepts only 0..2, not negative WORDs.
            if (static_cast<std::uint16_t>(spell->targetTypeAtCC) < 3u && targetUser == casterUser)
            {
                return true;
            }
            const auto *room = runtime.get_room_data(caster->roomNumber, caster->mapNumber);
            const bool roomOverride = room && room->roomType == 5 && runtime.allowTypeFiveRoomTargeting();
            if (!roomOverride && !runtime.privilegedUser(casterUser))
            {
                return false;
            }
        }

        switch (spell->targetTypeAtCC)
        {
        case 0:
        case 1:
        case 2:
            return targetUser == casterUser;
        case 3:
            return targetUser != casterUser;
        case 9:
        case 12:
            return targetUser != casterUser && !same_party(*caster, *target, casterUser, targetUser);
        case 10:
        case 13:
            return targetUser == casterUser || same_party(*caster, *target, casterUser, targetUser);
        case 5:
        case 11:
        default:
            return true;
        }
    }

    // 0043f1e4. This combines monster ownership, bad-attack ability 158, legal
    // protection, and the spell's player/monster target mode.
    bool is_valid_monster_target(const SpellRecord *spell, const PlayerRecord *caster, std::uint32_t monsterNumber,
                                 bool *ownedByOther, TargetValidationRuntime &runtime)
    {
        const auto *monster = runtime.get_monster_data(monsterNumber);
        if (!monster || !spell || !caster || !ownedByOther)
        {
            return false;
        }
        const auto *known = runtime.get_known_monster_data(monster->templateId);
        if (!known)
        {
            return false;
        }

        *ownedByOther = false;
        if ((monster->stateAt106 == 0 || monster->stateAt106 == 4) &&
            runtime.sameas(monster->ownerName, caster->name) == 0)
        {
            *ownedByOther = true;
        }
        if (!monster_accepts_spell_attack(monster, known, spell, runtime, runtime, runtime))
        {
            return false;
        }

        switch (spell->targetTypeAtCC)
        {
        case 0:
        case 1:
        case 2:
        case 7:
            return false;
        case 9:
        case 12:
            if ((monster->flagsAt128 & 1u) == 0 && monster->attackBlockAt116 == 0)
            {
                if (runtime.sameas(monster->ownerName, caster->name) != 0)
                {
                    return true;
                }
            }
            else if (runtime.sameas(monster->ownerName, caster->name) != 0)
            {
                return false;
            }
            if ((monster->kindAt12C == 5 || monster->kindAt12C == 0x25) && caster->legalScore < 40)
            {
                return false;
            }
            return monster->stateAt106 != 4;
        case 10:
        case 13:
            return (monster->flagsAt128 & 1u) != 0 && runtime.sameas(monster->ownerName, caster->name) != 0;
        case 3:
        case 5:
        case 11:
        default:
            return true;
        }
    }

    // 0043f3a7. Selection flags are stored on players and monsters for the later
    // spell application pass. resultFlags starts at 2; bit 0 records evil impact
    // and bit 1 remains set only while that impact can stay protected.
    int count_valid_targets(const SpellRecord *spell, PlayerRecord &caster, int *playerCount, int *monsterCount,
                            int casterUser, std::uint8_t *resultFlags, TargetValidationRuntime &runtime)
    {
        if (!spell || !playerCount || !monsterCount || !resultFlags)
        {
            return 0;
        }
        *playerCount = 0;
        *monsterCount = 0;
        *resultFlags = 2;

        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, runtime))
            {
                continue;
            }
            auto *target = runtime.get_player(user);
            if (!target)
            {
                continue;
            }

            bool givesEvil = false;
            if (!is_valid_target(spell, &caster, target, casterUser, user, &givesEvil, runtime))
            {
                target->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0010u);
                continue;
            }

            const bool resisted = resistance_succeeds(*spell, *target, 98, runtime);
            if (resisted)
            {
                append_resist_message(*target, runtime);
            }
            else
            {
                if (givesEvil)
                {
                    *resultFlags |= 1;
                    if (target->movementBlockAt5F6 == 0 || (caster.flagsAt6F4 & 0x2000u) != 0)
                    {
                        *resultFlags &= static_cast<std::uint8_t>(~2u);
                    }
                }
                ++*playerCount;
                target->flagsAt7C8 |= 0x0010u;
            }
            if (spell->typeAtC4 != 3)
            {
                target->flagsAt6F4 &= static_cast<std::uint16_t>(0xfbfb);
            }
        }

        const auto targetType = spell->targetTypeAtCC;
        if (targetType == 3 || targetType == 5 || targetType == 9 || targetType == 11 || targetType == 12)
        {
            const auto *room = runtime.get_room_data(caster.roomNumber, caster.mapNumber);
            if (!room)
            {
                return *playerCount;
            }
            for (std::size_t slot = 0; slot < 15; ++slot)
            {
                const auto monsterNumber = room->monsterIds[slot];
                if (monsterNumber == 0)
                {
                    continue;
                }
                bool ownedByOther = false;
                if (!is_valid_monster_target(spell, &caster, monsterNumber, &ownedByOther, runtime))
                {
                    continue;
                }
                // 0043f5c3 reloads the room slot after the predicate's callbacks.
                auto *monster = runtime.get_monster_data_for_update(room->monsterIds[slot]);
                if (!monster)
                {
                    continue;
                }
                monster->flagsAt128 |= 4u;
                ++*monsterCount;
                if (ownedByOther)
                {
                    *resultFlags |= 1;
                    *resultFlags &= static_cast<std::uint8_t>(~2u);
                }
            }
        }
        return *playerCount + *monsterCount;
    }

    // 00425f65. Monster casting selects same-room players only. Its resistance cap
    // is 97, one lower than the player-casting path, and the original spell record
    // is reloaded if nested cache lookups replace the current spell cache slot.
    int monster_count_valid_targets(const SpellRecord *spell, const MonsterRecord *caster, int *playerCount,
                                    int *monsterCount, TargetValidationRuntime &runtime)
    {
        if (!spell || !caster || !playerCount || !monsterCount)
        {
            return 0;
        }
        const auto originalSpell = spell->number;
        *playerCount = 0;
        *monsterCount = 0;

        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            if (is_active_game_user(user, runtime))
            {
                auto *target = runtime.get_player(user);
                if (target && caster->roomNumber == target->roomNumber && caster->mapNumber == target->mapNumber &&
                    !resistance_succeeds(*spell, *target, 97, runtime))
                {
                    ++*playerCount;
                    target->flagsAt7C8 |= 0x0010u;
                }
            }
            if (spell->number != originalSpell)
            {
                spell = runtime.get_spell_data(originalSpell);
                // 0042608b retains NULL too: the loop rechecks nterms, then a
                // later spell read may fault. A last-user reload can still return.
            }
        }
        return *playerCount + *monsterCount;
    }

    // 0043fa18. Adds the one-time room warning (other user -1, ten points, reason
    // 11), then adds zero-point relationship entries for selected player targets.
    bool add_evil_warnings_to_room(const SpellRecord *spell, int casterUser, bool warningAlreadyAdded,
                                   EvilWarningRuntime &runtime)
    {
        auto *caster = runtime.get_player(casterUser);
        if (!caster)
        {
            return true;
        }
        if (warningAlreadyAdded && runtime.addEvilPoints(casterUser, -1, 10, 0x0b, false))
        {
            return true;
        }

        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, runtime))
            {
                continue;
            }
            auto *target = runtime.get_player(user);
            if (!target)
            {
                continue;
            }
            bool givesEvil = false;
            if (!is_valid_target(spell, caster, target, casterUser, user, &givesEvil, runtime) ||
                (target->flagsAt7C8 & 0x0010u) == 0)
            {
                continue;
            }
            if (!warningAlreadyAdded && givesEvil)
            {
                if (runtime.addEvilPoints(casterUser, -1, 10, 0x0b, false))
                {
                    return true;
                }
                warningAlreadyAdded = true;
            }
            runtime.addEvilPoints(casterUser, user, 0, 0x0b, false);
        }

        // 0043faee reads the target WORD unconditionally after the player scan.
        // The ordinary caster rejects NULL earlier; this helper can still fault.
        const auto targetType = spell->targetTypeAtCC;
        if (targetType != 3 && targetType != 5 && targetType != 9 && targetType != 11 && targetType != 12)
        {
            return false;
        }
        const auto *room = runtime.get_room_data(caster->roomNumber, caster->mapNumber);
        if (!room)
        {
            return true;
        }
        for (const auto monsterNumber : room->monsterIds)
        {
            if (monsterNumber == 0)
            {
                continue;
            }
            bool ownedByOther = false;
            if (is_valid_monster_target(spell, caster, monsterNumber, &ownedByOther, runtime) && ownedByOther &&
                !warningAlreadyAdded)
            {
                return runtime.addEvilPoints(casterUser, -1, 10, 0x0b, false);
            }
        }
        return false;
    }

} // namespace wccmmud
