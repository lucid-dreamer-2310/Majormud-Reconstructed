#include "no_target_cast_methods.hpp"
#include "no_target_cast_text.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {
        namespace text = no_target_cast_text;

        template <class... Args> std::string formatText(const char *format, Args... args)
        {
            const auto length = std::snprintf(nullptr, 0, format, args...);
            std::string result(static_cast<std::size_t>(length) + 1, '\0');
            std::snprintf(result.data(), result.size(), format, args...);
            result.resize(static_cast<std::size_t>(length));
            return result;
        }

        std::int32_t signed32(std::uint32_t bits)
        {
            std::int32_t result;
            std::memcpy(&result, &bits, sizeof(result));
            return result;
        }

        std::int16_t signed16(std::uint16_t bits)
        {
            std::int16_t result;
            std::memcpy(&result, &bits, sizeof(result));
            return result;
        }

        std::int32_t add32(std::int32_t a, std::int32_t b)
        {
            return signed32(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b));
        }

        std::int32_t sub32(std::int32_t a, std::int32_t b)
        {
            return signed32(static_cast<std::uint32_t>(a) - static_cast<std::uint32_t>(b));
        }

        std::int16_t add16(std::int16_t a, std::int32_t b)
        {
            return signed16(static_cast<std::uint16_t>(static_cast<std::uint16_t>(a) + static_cast<std::uint16_t>(b)));
        }

        std::int16_t sub16(std::int16_t a, std::int32_t b)
        {
            return signed16(static_cast<std::uint16_t>(static_cast<std::uint16_t>(a) - static_cast<std::uint16_t>(b)));
        }

        std::uint16_t addUnsigned16(std::uint16_t a, std::int32_t b)
        {
            return static_cast<std::uint16_t>(a + static_cast<std::uint16_t>(b));
        }

        std::int32_t productPercent(std::int32_t a, std::int32_t b)
        {
            // Native IMUL/CDQ/IDIV discards the high half before signed division.
            return signed32(static_cast<std::uint32_t>(a) * static_cast<std::uint32_t>(b)) / 100;
        }

        void clearActiveSpell(PlayerRecord &player, int slot)
        {
            player.activeSpells[slot] = 0;
            player.activeSpellValues[slot] = 0;
            player.activeSpellRounds[slot] = 0;
        }

        bool singleTarget(const SpellRecord &spell)
        {
            return spell.targetTypeAtCC == 1 || spell.targetTypeAtCC == 2 || spell.targetTypeAtCC == 6;
        }

        bool areaTarget(const SpellRecord &spell)
        {
            switch (spell.targetTypeAtCC)
            {
            case 3:
            case 5:
            case 9:
            case 10:
            case 11:
            case 12:
            case 13:
                return true;
            default:
                return false;
            }
        }

        bool includesMonsters(const SpellRecord &spell)
        {
            return spell.targetTypeAtCC == 3 || spell.targetTypeAtCC == 9 || spell.targetTypeAtCC == 12 ||
                   spell.targetTypeAtCC == 11 || spell.targetTypeAtCC == 5;
        }

        bool arenaExempt(const RoomRecord &room, const NoTargetCastSettings &settings)
        {
            return room.roomType == 5 && settings.arenaCombatExemption;
        }

        // Locals of the original frame, organized by their role. currentPlayer retains
        // native EBX across ability cases, including failed area-player cache lookups.
        struct NoTargetEffects
        {
                const SpellRecord &spell;
                int user;
                PlayerRecord &caster;
                PlayerRecord *currentPlayer;
                RoomRecord *room;
                NoTargetCastState &globals;
                NoTargetCastRuntime &runtime;
                NoTargetCastFrameResidue frame;
                int playerCount;
                std::uint8_t targetFlags;
                bool hostileAbility;
                bool displayed = false;
                std::uint8_t targetGivesEvil = 0;
                std::int32_t chainedSpell = 0;
                std::int32_t chainChance = 100;
                std::int32_t originalRoll = 0;
                std::int32_t dividedRoll = 0;
                std::int32_t value = 0;     // [ebp-98]
                std::int32_t perTarget = 0; // [ebp-94]
                int slot = 0;               // EDI, also an erroneous display target for ability 15

                void display(int targetUser, const char *name, std::int32_t amount)
                {
                    if (!displayed)
                    {
                        runtime.displaySpellSuccess(user, targetUser, &spell, &caster, name, amount);
                    }
                    // Deliberately no assignment: many native player loops keep this false.
                }

                void displayCurrentPlayer(int targetUser, std::int32_t amount)
                {
                    // Gate before forming a field address through the retained EBX pointer.
                    if (!displayed)
                    {
                        runtime.displaySpellSuccess(user, targetUser, &spell, &caster, currentPlayer->name, amount);
                    }
                }

                void selfDuration()
                {
                    if (!displayed)
                    {
                        runtime.addCastSpellToUser(user, spell.number, spell.durationAtCE, value, &spell, user, &caster,
                                                   true);
                    }
                    displayed = true;
                }

                void roomDuration()
                {
                    if (!displayed)
                    {
                        runtime.addDurationSpellToRoom(&spell, perTarget, user);
                    }
                    displayed = true;
                }

                void silly()
                {
                    runtime.sillySpell(user, &spell, 0);
                }

                bool loadAreaPlayer(int targetUser, bool flagsBeforeValidation, bool requireSameRoom = false)
                {
                    if (!runtime.userInGame(targetUser))
                    {
                        return false;
                    }
                    currentPlayer = runtime.getPlayer(targetUser);
                    if (!currentPlayer)
                    {
                        return false;
                    }
                    if (flagsBeforeValidation && !(currentPlayer->flagsAt7C8 & 0x10))
                    {
                        return false;
                    }
                    if (!runtime.isValidTarget(&spell, &caster, currentPlayer, user, targetUser, &targetGivesEvil))
                    {
                        return false;
                    }
                    if (!flagsBeforeValidation && !(currentPlayer->flagsAt7C8 & 0x10))
                    {
                        return false;
                    }
                    if (requireSameRoom && (caster.roomNumber != currentPlayer->roomNumber ||
                                            caster.mapNumber != currentPlayer->mapNumber))
                    {
                        return false;
                    }
                    return true;
                }

                bool hostilityAllowsCurrentPlayer() const
                {
                    return targetGivesEvil == 0 || !hostileAbility || !(targetFlags & 2) ||
                           !(caster.flagsAt700 & 0x10) || currentPlayer->movementBlockAt5F6 == 0;
                }

                bool reloadRoom()
                {
                    room = runtime.getRoomData(caster.roomNumber, caster.mapNumber);
                    return room != nullptr;
                }

                MonsterRecord *loadAreaMonster(int index)
                {
                    if (!room->monsterIds[index])
                    {
                        return nullptr;
                    }
                    if (!runtime.isValidMonsterTarget(&spell, &caster, room->monsterIds[index], &targetGivesEvil, 1))
                    {
                        return nullptr;
                    }
                    // Re-read the room slot after the validation callback, like the DLL.
                    return runtime.getMonsterData(room->monsterIds[index]);
                }

                bool repeatedUndeadGate(MonsterRecord *monster)
                {
                    bool rejected = false;
                    for (int scan = 0; scan < 10; ++scan)
                    {
                        // TODO: native behavior: compares the current effect slot, not scan.
                        // Keep the loop and its pre-null-check record access (0044190a/44208b).
                        if (spell.abilityIds[slot] == 23)
                        {
                            frame.knownMonsterAtMinus14 = runtime.getKnownMonsterData(monster->templateId);
                            if (frame.knownMonsterAtMinus14.read()->undeadAtAD == 0)
                            {
                                runtime.append(formatText(text::noEffectOnMonster, monster->name));
                                runtime.tell_user(user);
                                rejected = true;
                            }
                        }
                    }
                    return rejected;
                }

                void finishPlayer(int targetUser, std::int32_t recoveryDamage, bool knock = true)
                {
                    if (runtime.checkKillUser(currentPlayer, targetUser))
                    {
                        runtime.distributeExperience(user, 0, targetUser, 0xffff, caster.roomNumber, caster.mapNumber);
                    }
                    else if (knock && currentPlayer->healthAtB0 < 1 &&
                             add32(currentPlayer->healthAtB0, recoveryDamage) > 0)
                    {
                        runtime.knockPlayerDown(-1, currentPlayer);
                    }
                }

                void monsterAggression(MonsterRecord &monster)
                {
                    if (monster.kindAt12C == 0x25)
                    {
                        if (runtime.sameas(monster.ownerName, caster.name) != 0)
                        {
                            monster.attackBlockAt116 = 0;
                        }
                    }
                    else if (runtime.genrdn(1, 100) < monster.followChanceAt108)
                    {
                        monster.dirty = 1;
                        runtime.copyString(monster.ownerName, caster.name);
                        monster.attackBlockAt116 = 0;
                    }
                }

                template <class KnownSlot> void finishMonster(MonsterRecord &monster, KnownSlot &known)
                {
                    const auto number = monster.number;
                    const auto templateId = monster.templateId;
                    if (runtime.checkKillMonster(&monster, user))
                    {
                        known = runtime.getKnownMonsterData(templateId);
                        const KnownMonsterRecord *record = known;
                        const auto experience = record ? record->experienceAt74 * record->levelAt58 : 1u;
                        runtime.distributeExperience(user, experience, -1, number, caster.roomNumber, caster.mapNumber);
                        runtime.killAutocombatAgainstMonster(number);
                    }
                    else
                    {
                        monsterAggression(monster);
                    }
                }

                void resist(MonsterRecord &monster, std::int32_t &amount)
                {
                    display(-1, monster.name, amount);
                    displayed = true;
                    runtime.append(text::resistanceColour);
                    runtime.append(formatText(text::monsterResists, monster.name));
                    runtime.tell_user(user);
                    amount = 0; // Native zero persists for subsequent monsters in this effect.
                }

                std::int32_t monsterResistance(MonsterRecord &monster, const KnownMonsterRecord *known)
                {
                    const auto ability = runtime.getMonsterAbilityValue(36, 0, &monster, known);
                    const auto base = runtime.readKnownMonsterResistance(known);
                    return std::max(1, add32(ability, base));
                }

                void charmPlayerDamage()
                {
                    // The area path does NOT initialize frame.damageAtMinus74. A previous
                    // target's final damage or the supplied entry residue becomes the next
                    // resistance value when ability 51 is absent and resistance <= 50.
                    auto &damage = frame.damageAtMinus74;
                    if (runtime.userHasAbility(51, -1, currentPlayer))
                    {
                        damage = currentPlayer->magicResistanceCopy / 2;
                        if (damage > 75)
                        {
                            damage = 75;
                        }
                        else if (damage < 0)
                        {
                            damage = 0;
                        }
                    }
                    else
                    {
                        if (static_cast<std::int32_t>(currentPlayer->magicResistanceCopy) - 50 > 0)
                        {
                            damage = (static_cast<std::int32_t>(currentPlayer->magicResistanceCopy) - 50) / 2;
                        }
                        if (damage > 50)
                        {
                            damage = 50;
                        }
                    }
                    if (damage == 0)
                    {
                        if (runtime.userHasAbility(51, -1, currentPlayer))
                        {
                            damage = value;
                        }
                        else
                        {
                            damage = add32(value, productPercent(value, 50 - currentPlayer->magicResistanceCopy));
                        }
                    }
                    else
                    {
                        damage = sub32(value, productPercent(value, damage));
                    }
                }

                bool removeNamedSpells();
                void damage();
                void charmDamage();
                void drainLife();
                void energy();
                void heal();
                void mana();
                void poison();
                void cure();
                void summon();
                void dispelAbility();
                void dispelCharm();
                void uncurse();
                void statBuff(std::uint16_t PlayerRecord::*field);
                void maximumHealthBuff();
                void apply();
                void relocate();
        };

        bool NoTargetEffects::removeNamedSpells()
        {
            // 00440931..00440d26: abilities 122 and 153 run before the effect switch.
            for (int abilitySlot = 0; abilitySlot < 10; ++abilitySlot)
            {
                if (spell.abilityIds[abilitySlot] != 122 && spell.abilityIds[abilitySlot] != 153)
                {
                    continue;
                }
                const auto number =
                    static_cast<std::uint32_t>(static_cast<std::int32_t>(spell.abilityValues[abilitySlot]));
                if (number == 0)
                {
                    continue;
                }
                if (runtime.diagnosticMode(user) == 1)
                {
                    runtime.append(formatText(text::dispelDiagnostic, signed32(number)));
                    runtime.tell_user(user);
                }
                if (singleTarget(spell))
                {
                    for (int activeSlot = 0; activeSlot < 10; ++activeSlot)
                    {
                        if (currentPlayer->activeSpells[activeSlot] == 0 ||
                            currentPlayer->activeSpells[activeSlot] != number)
                        {
                            continue;
                        }
                        auto *removed = runtime.getSpellData(currentPlayer->activeSpells[activeSlot]);
                        if (!removed)
                        {
                            clearActiveSpell(*currentPlayer, activeSlot);
                            continue;
                        }
                        displayCurrentPlayer(user, originalRoll);
                        removed = runtime.getSpellData(currentPlayer->activeSpells[activeSlot]);
                        const auto oldValue = currentPlayer->activeSpellValues[activeSlot];
                        clearActiveSpell(*currentPlayer, activeSlot);
                        runtime.terminatePlayerSpell(user, currentPlayer, removed, oldValue,
                                                     spell.abilityIds[abilitySlot] == 122);
                        runtime.calculateSecondaryStats(user, 2);
                        return true; // Native returns immediately, skipping the ordinary tail.
                    }
                }
                else if (areaTarget(spell))
                {
                    for (int target = 0; target < runtime.terminalCount(); ++target)
                    {
                        if (!runtime.userInGame(target))
                        {
                            continue;
                        }
                        // This prepass uses its own pointer; EBX is restored afterwards.
                        auto *player = runtime.getPlayer(target);
                        if (runtime.diagnosticMode(user) == 1)
                        {
                            runtime.append(
                                formatText(text::targetDiagnostic, player ? player->name : text::missingTarget));
                            runtime.tell_user(user);
                        }
                        if (!player || !runtime.isValidTarget(&spell, &caster, player, user, target, &targetGivesEvil))
                        {
                            continue;
                        }
                        if (!(player->flagsAt7C8 & 0x10) || caster.roomNumber != player->roomNumber ||
                            caster.mapNumber != player->mapNumber)
                        {
                            continue;
                        }
                        for (int activeSlot = 0; activeSlot < 10; ++activeSlot)
                        {
                            if (player->activeSpells[activeSlot] != number)
                            {
                                continue;
                            }
                            auto *removed = runtime.getSpellData(player->activeSpells[activeSlot]);
                            if (!removed)
                            {
                                clearActiveSpell(*player, activeSlot);
                                continue;
                            }
                            // Native display uses caster user as both terminal arguments.
                            display(user, player->name, originalRoll);
                            displayed = true;
                            removed = runtime.getSpellData(player->activeSpells[activeSlot]);
                            const auto oldValue = player->activeSpellValues[activeSlot];
                            clearActiveSpell(*player, activeSlot);
                            runtime.terminatePlayerSpell(target, player, removed, oldValue,
                                                         spell.abilityIds[abilitySlot] == 122);
                            runtime.calculateSecondaryStats(target, 2);
                            player->flagsAt7C8 &= 0xffef;
                        }
                    }
                    displayed = false;
                    currentPlayer = &caster;
                }
            }
            return false;
        }

        void NoTargetEffects::damage()
        {
            if (singleTarget(spell))
            {
                if (spell.durationAtCE != 0)
                {
                    selfDuration();
                    return;
                }
                frame.damageAtMinus74 = runtime.applyCastingCostModifier(value, &caster);
                currentPlayer->healthAtB0 = sub16(currentPlayer->healthAtB0, frame.damageAtMinus74);
                displayCurrentPlayer(user, frame.damageAtMinus74);
                displayed = true;
                finishPlayer(user, frame.damageAtMinus74);
            }
            else if (areaTarget(spell))
            {
                if (spell.durationAtCE != 0)
                {
                    roomDuration();
                    return;
                }
                for (int target = 0; target < runtime.terminalCount(); ++target)
                {
                    if (target == user && spell.targetTypeAtCC != 5 && spell.targetTypeAtCC != 13 &&
                        spell.targetTypeAtCC != 10)
                    {
                        continue;
                    }
                    if (!loadAreaPlayer(target, false, true) || !hostilityAllowsCurrentPlayer())
                    {
                        continue;
                    }
                    const auto modifier = runtime.getSpellRandomModifier(&spell, currentPlayer);
                    const auto amount = productPercent(sub32(100, modifier), perTarget);
                    currentPlayer->healthAtB0 = sub16(currentPlayer->healthAtB0, amount);
                    displayCurrentPlayer(target, amount);
                    finishPlayer(target, perTarget); // unreduced amount in the native downing test
                }
                if (includesMonsters(spell))
                {
                    if (!reloadRoom())
                    {
                        return;
                    }
                    for (int index = 0; index < 15; ++index)
                    {
                        if (!room->monsterIds[index] ||
                            !runtime.isValidMonsterTarget(&spell, &caster, room->monsterIds[index], &targetGivesEvil,
                                                          1))
                        {
                            continue;
                        }
                        auto *monster = runtime.getMonsterData(room->monsterIds[index]);
                        const bool rejected = repeatedUndeadGate(monster);
                        if (!monster || rejected)
                        {
                            continue;
                        }
                        frame.knownMonsterAtMinus14 = runtime.getKnownMonsterData(monster->templateId);
                        monster->dirty = 1;
                        const auto resistance = monsterResistance(*monster, frame.knownMonsterAtMinus14);
                        const auto roll = runtime.genrdn(1, 100);
                        const auto unusedChance = std::min(resistance / 2, 98);
                        (void)unusedChance; // computed by native code, but CMP tests 999 instead
                        if (roll <= 999)
                        {
                            display(-1, monster->name, perTarget);
                            displayed = true;
                            monster->currentHealthAt18 = sub16(monster->currentHealthAt18, perTarget);
                        }
                        else
                        {
                            resist(*monster, perTarget);
                        }
                        finishMonster(*monster, frame.knownMonsterAtMinus14);
                    }
                }
                displayed = true;
            }
        }

        void NoTargetEffects::charmDamage()
        {
            // Unlike ability 1, ability 17 has no duration gate in either target branch.
            if (singleTarget(spell))
            {
                const auto modifier = runtime.getUserAbilityValue(165, -1, &caster, 0, nullptr);
                value = add32(value, productPercent(modifier, value));
                frame.damageAtMinus74 = 0;
                charmPlayerDamage();
                currentPlayer->healthAtB0 = sub16(currentPlayer->healthAtB0, frame.damageAtMinus74);
                displayCurrentPlayer(user, frame.damageAtMinus74);
                displayed = true;
                finishPlayer(user, frame.damageAtMinus74);
            }
            else if (areaTarget(spell))
            {
                for (int target = 0; target < runtime.terminalCount(); ++target)
                {
                    if (!loadAreaPlayer(target, true) || !hostilityAllowsCurrentPlayer())
                    {
                        continue;
                    }
                    const auto modifier = runtime.getSpellRandomModifier(&spell, currentPlayer);
                    value = productPercent(sub32(100, modifier), perTarget);
                    charmPlayerDamage(); // TODO: native behavior: no reset of [ebp-74].
                    currentPlayer->healthAtB0 = sub16(currentPlayer->healthAtB0, frame.damageAtMinus74);
                    displayCurrentPlayer(target, frame.damageAtMinus74);
                    finishPlayer(target, perTarget);
                }
                if (includesMonsters(spell))
                {
                    if (!reloadRoom())
                    {
                        return;
                    }
                    for (int index = 0; index < 15; ++index)
                    {
                        if (!room->monsterIds[index] ||
                            !runtime.isValidMonsterTarget(&spell, &caster, room->monsterIds[index], &targetGivesEvil,
                                                          1))
                        {
                            continue;
                        }
                        auto *monster = runtime.getMonsterData(room->monsterIds[index]);
                        const bool rejected = repeatedUndeadGate(monster);
                        if (!monster || rejected)
                        {
                            continue;
                        }
                        std::int32_t resistance = 0;
                        const auto *known = runtime.getKnownMonsterData(monster->templateId); // [ebp-c4]
                        if (known)
                        {
                            resistance = monsterResistance(*monster, known);
                        }
                        const auto modifier = runtime.getUserAbilityValue(165, -1, &caster, 0, nullptr);
                        value = add32(value, productPercent(modifier, value)); // accumulates per monster
                        auto &amount = frame.damageAtMinus74;
                        amount = 0;
                        if (runtime.monsterHasAbility(51, 0, monster, known))
                        {
                            amount = resistance / 2;
                            if (amount > 75)
                            {
                                amount = 75;
                            }
                            else if (amount < 0)
                            {
                                amount = 0;
                            }
                        }
                        else
                        {
                            if (sub32(resistance, 50) > 0)
                            {
                                amount = sub32(resistance, 50) / 2;
                            }
                            if (amount > 50)
                            {
                                amount = 50;
                            }
                        }
                        if (amount == 0)
                        {
                            if (runtime.monsterHasAbility(51, 0, monster, known))
                            {
                                amount = value;
                            }
                            else
                            {
                                amount = add32(value, productPercent(value, sub32(50, resistance)));
                            }
                        }
                        else
                        {
                            amount = sub32(value, productPercent(value, amount));
                        }
                        monster->dirty = 1;
                        // Native repeats this lookup/read even after a missing template.
                        resistance = monsterResistance(*monster, known);
                        const auto roll = runtime.genrdn(1, 100);
                        const auto unusedChance = std::min(resistance / 10, 98);
                        (void)unusedChance; // native threshold is again 999
                        if (roll <= 999)
                        {
                            display(-1, monster->name, amount);
                            displayed = true;
                            monster->currentHealthAt18 = sub16(monster->currentHealthAt18, amount);
                        }
                        else
                        {
                            resist(*monster, amount.reference());
                        }
                        finishMonster(*monster, known); // does NOT assign the shared [ebp-14] slot
                    }
                }
                displayed = true;
            }
        }

        void NoTargetEffects::drainLife()
        {
            if (singleTarget(spell))
            {
                silly();
                return;
            }
            if (!areaTarget(spell))
            {
                return;
            }
            if (spell.durationAtCE != 0)
            {
                silly();
                return;
            }
            for (int target = 0; target < runtime.terminalCount(); ++target)
            {
                if (!loadAreaPlayer(target, true) || !hostilityAllowsCurrentPlayer())
                {
                    continue;
                }
                const auto modifier = runtime.getSpellRandomModifier(&spell, currentPlayer);
                const auto amount = productPercent(sub32(100, modifier), perTarget);
                currentPlayer->healthAtB0 = sub16(currentPlayer->healthAtB0, amount);
                caster.healthAtB0 = add16(caster.healthAtB0, amount);
                if (caster.healthAtB0 > signed16(caster.maximumHitPoints))
                {
                    caster.healthAtB0 = signed16(caster.maximumHitPoints);
                }
                displayCurrentPlayer(target, amount);
                finishPlayer(target, perTarget);
            }
            if (includesMonsters(spell))
            {
                if (!reloadRoom())
                {
                    return;
                }
                for (int index = 0; index < 15; ++index)
                {
                    auto *monster = loadAreaMonster(index);
                    if (!monster)
                    {
                        continue;
                    }
                    monster->dirty = 1;
                    // TODO: native behavior: no template lookup before this stale-pointer read.
                    const auto resistance = monsterResistance(*monster, frame.knownMonsterAtMinus14);
                    const auto roll = runtime.genrdn(1, 100);
                    const auto chance = std::min(resistance / 2, 98);
                    if (roll > chance)
                    {
                        display(-1, monster->name, perTarget);
                        displayed = true;
                        monster->currentHealthAt18 = sub16(monster->currentHealthAt18, perTarget);
                        caster.healthAtB0 = add16(caster.healthAtB0, perTarget);
                        if (caster.healthAtB0 > signed16(caster.maximumHitPoints))
                        {
                            caster.healthAtB0 = signed16(caster.maximumHitPoints);
                        }
                    }
                    else
                    {
                        resist(*monster, perTarget);
                    }
                    finishMonster(*monster, frame.knownMonsterAtMinus14);
                }
            }
            displayed = true;
        }

        void NoTargetEffects::energy()
        {
            if (singleTarget(spell))
            {
                if (spell.durationAtCE == 0)
                {
                    currentPlayer->energyAtBA = addUnsigned16(currentPlayer->energyAtBA, value);
                }
                else
                {
                    selfDuration();
                }
            }
            else if (areaTarget(spell))
            {
                if (spell.durationAtCE != 0)
                {
                    roomDuration();
                    return;
                }
                for (int target = 0; target < runtime.terminalCount(); ++target)
                {
                    if (!loadAreaPlayer(target, true) || !hostilityAllowsCurrentPlayer())
                    {
                        continue;
                    }
                    const auto modifier = runtime.getSpellRandomModifier(&spell, currentPlayer);
                    const auto amount = productPercent(sub32(100, modifier), perTarget);
                    currentPlayer->energyAtBA = addUnsigned16(currentPlayer->energyAtBA, amount);
                    displayCurrentPlayer(target, amount);
                    finishPlayer(target, 0, false); // The original still checks for death here.
                }
                if (includesMonsters(spell))
                {
                    if (!reloadRoom())
                    {
                        return;
                    }
                    for (int index = 0; index < 15; ++index)
                    {
                        auto *monster = loadAreaMonster(index);
                        if (!monster)
                        {
                            continue;
                        }
                        monster->dirty = 1;
                        monster->energyAt16 = addUnsigned16(monster->energyAt16, perTarget);
                    }
                }
                displayed = true;
            }
        }

        void NoTargetEffects::heal()
        {
            if (singleTarget(spell))
            {
                if (spell.durationAtCE != 0)
                {
                    selfDuration();
                    return;
                }
                if (signed16(caster.maximumHitPoints) < add32(caster.healthAtB0, value))
                {
                    value = signed16(caster.maximumHitPoints) - caster.healthAtB0;
                }
                caster.healthAtB0 = add16(caster.healthAtB0, value);
                display(-1, caster.name, originalRoll); // original roll, even after capping/override
                displayed = true;
            }
            else if (areaTarget(spell))
            {
                if (playerCount < 2 && spell.targetTypeAtCC == 3)
                {
                    runtime.append(text::onlyOneInRoom);
                    runtime.tell_user(user);
                    return;
                }
                if (spell.durationAtCE != 0)
                {
                    roomDuration();
                    return;
                }
                for (int target = 0; target < runtime.terminalCount(); ++target)
                {
                    if (!loadAreaPlayer(target, true) || !hostilityAllowsCurrentPlayer())
                    {
                        continue;
                    }
                    auto amount = perTarget;
                    if (signed16(currentPlayer->maximumHitPoints) < add32(currentPlayer->healthAtB0, perTarget))
                    {
                        amount = signed16(currentPlayer->maximumHitPoints) - currentPlayer->healthAtB0;
                    }
                    if (amount < 0)
                    {
                        amount = 0;
                    }
                    currentPlayer->healthAtB0 = add16(currentPlayer->healthAtB0, amount);
                    displayCurrentPlayer(target, perTarget);
                }
                if (includesMonsters(spell))
                {
                    if (!reloadRoom())
                    {
                        return;
                    }
                    for (int index = 0; index < 15; ++index)
                    {
                        auto *monster = loadAreaMonster(index);
                        if (!monster)
                        {
                            continue;
                        }
                        auto amount = perTarget;
                        if (monster->maximumHealthAt104 < add32(monster->currentHealthAt18, perTarget))
                        {
                            amount = monster->maximumHealthAt104 - monster->currentHealthAt18;
                        }
                        // No lower clamp for monsters: a negative delta is applied.
                        if (amount != 0)
                        {
                            monster->dirty = 1;
                            monster->currentHealthAt18 = add16(monster->currentHealthAt18, amount);
                            display(-1, monster->name, perTarget);
                            displayed = true;
                        }
                    }
                }
                displayed = true;
            }
        }

        void NoTargetEffects::mana()
        {
            if (singleTarget(spell))
            {
                if (spell.durationAtCE != 0)
                {
                    selfDuration();
                    return;
                }
                if (caster.maximumMana < add32(caster.currentMana, value))
                {
                    value = caster.maximumMana - caster.currentMana;
                }
                caster.currentMana = add16(caster.currentMana, value);
                if (caster.currentMana < 0)
                {
                    caster.currentMana = 0;
                }
                display(-1, caster.name, value);
                displayed = true;
            }
            else if (areaTarget(spell))
            {
                if (playerCount < 2 && spell.targetTypeAtCC == 3)
                {
                    runtime.append(text::onlyOneInRoom);
                    runtime.tell_user(user);
                    return;
                }
                if (spell.durationAtCE != 0)
                {
                    roomDuration();
                    return;
                }
                for (int target = 0; target < runtime.terminalCount(); ++target)
                {
                    if (!loadAreaPlayer(target, true) || !hostilityAllowsCurrentPlayer())
                    {
                        continue;
                    }
                    auto amount = perTarget;
                    if (currentPlayer->maximumMana < add32(currentPlayer->currentMana, perTarget))
                    {
                        amount = currentPlayer->maximumMana - currentPlayer->currentMana;
                    }
                    currentPlayer->currentMana = add16(currentPlayer->currentMana, amount);
                    displayCurrentPlayer(target, amount); // area has no negative-mana clamp
                }
                displayed = true;
            }
        }

        void NoTargetEffects::poison()
        {
            if (singleTarget(spell))
            {
                if (runtime.userHasAbility(21, -1, currentPlayer))
                {
                    return;
                }
                if (currentPlayer->spellStateAtBE < value)
                {
                    currentPlayer->spellStateAtBE = signed16(value);
                }
                if (spell.durationAtCE == 0)
                {
                    displayCurrentPlayer(user, value);
                    displayed = true;
                }
                else
                {
                    selfDuration();
                }
            }
            else if (areaTarget(spell))
            {
                // Keep the native duration branch choice fixed across the callbacks.
                const bool duration = spell.durationAtCE != 0;
                for (int target = 0; target < runtime.terminalCount(); ++target)
                {
                    if (!loadAreaPlayer(target, true) || runtime.userHasAbility(21, -1, currentPlayer) ||
                        !hostilityAllowsCurrentPlayer())
                    {
                        continue;
                    }
                    if (currentPlayer->spellStateAtBE < perTarget)
                    {
                        currentPlayer->spellStateAtBE = signed16(perTarget);
                    }
                    if (!duration)
                    {
                        displayCurrentPlayer(target, perTarget);
                    }
                }
                if (includesMonsters(spell))
                {
                    if (!reloadRoom())
                    {
                        return;
                    }
                    for (int index = 0; index < 15; ++index)
                    {
                        auto *monster = loadAreaMonster(index);
                        if (!monster || runtime.monsterHasAbility(21, 0, monster, nullptr))
                        {
                            continue;
                        }
                        monster->dirty = 1;
                        if (monster->slowDrainAt14 < value)
                        {
                            monster->slowDrainAt14 = signed16(value);
                        }
                        if (!duration)
                        {
                            display(-1, monster->name, value); // full value for monsters
                            displayed = true;
                            monsterAggression(*monster);
                        }
                    }
                }
                if (duration)
                {
                    roomDuration();
                }
                else
                {
                    displayed = true;
                }
            }
        }

        void NoTargetEffects::cure()
        {
            if (singleTarget(spell))
            {
                if (spell.durationAtCE != 0)
                {
                    selfDuration();
                    return;
                }
                runtime.terminateFirstDurationSixSpell(user, &caster);
                currentPlayer->spellStateAtBE = sub16(currentPlayer->spellStateAtBE, value);
                if (currentPlayer->spellStateAtBE < 0)
                {
                    currentPlayer->spellStateAtBE = 0;
                }
                displayCurrentPlayer(-1, perTarget);
                displayed = true;
            }
            else if (areaTarget(spell))
            {
                if (spell.durationAtCE != 0)
                {
                    roomDuration();
                    return;
                }
                for (int target = 0; target < runtime.terminalCount(); ++target)
                {
                    if (!loadAreaPlayer(target, true) || runtime.userHasAbility(21, -1, currentPlayer) ||
                        !hostilityAllowsCurrentPlayer())
                    {
                        continue;
                    }
                    runtime.terminateFirstDurationSixSpell(target, currentPlayer);
                    currentPlayer->spellStateAtBE = sub16(currentPlayer->spellStateAtBE, perTarget);
                    // TODO: native behavior: this player-area path lacks the self clamp.
                    displayCurrentPlayer(target, perTarget);
                }
                if (includesMonsters(spell))
                {
                    if (!reloadRoom())
                    {
                        return;
                    }
                    for (int index = 0; index < 15; ++index)
                    {
                        auto *monster = loadAreaMonster(index);
                        if (!monster)
                        {
                            continue;
                        }
                        monster->dirty = 1;
                        // TODO: native behavior: subtract only when poison is BELOW value.
                        if (monster->slowDrainAt14 < value)
                        {
                            monster->slowDrainAt14 = sub16(monster->slowDrainAt14, value);
                        }
                        if (monster->slowDrainAt14 < 0)
                        {
                            monster->slowDrainAt14 = 0;
                        }
                        display(-1, monster->name, value);
                        displayed = true;
                    }
                }
                displayed = true;
            }
        }

        void NoTargetEffects::summon()
        {
            if (singleTarget(spell))
            {
                if (spell.durationAtCE != 0)
                {
                    silly();
                    return;
                }
                display(-1, text::everyone, value); // native does not set displayed
                const auto number = runtime.generateMonster(caster.roomNumber, caster.mapNumber, -1,
                                                            static_cast<std::uint32_t>(value), 0, 65000, -1, 0, true);
                if (number != 0)
                {
                    auto *monster = runtime.getMonsterData(number);
                    if (monster)
                    {
                        runtime.copyString(monster->ownerName, caster.name);
                        monster->attackBlockAt116 = 1;
                        monster->flagsAt128 |= 1; // no dirty-byte assignment in this branch
                    }
                }
            }
            else if (areaTarget(spell))
            {
                silly();
            }
        }

        void NoTargetEffects::dispelAbility()
        {
            if (singleTarget(spell) || spell.targetTypeAtCC == 13)
            {
                if (spell.durationAtCE != 0)
                {
                    silly();
                    return;
                }
                displayCurrentPlayer(user, value);
                displayed = true;
                for (int activeSlot = 0; activeSlot < 10; ++activeSlot)
                {
                    if (!currentPlayer->activeSpells[activeSlot])
                    {
                        continue;
                    }
                    const auto *removed = runtime.getSpellData(currentPlayer->activeSpells[activeSlot]);
                    if (!removed)
                    {
                        clearActiveSpell(*currentPlayer, activeSlot);
                        continue;
                    }
                    if (value == -1 || runtime.spellHasAbility(static_cast<std::uint32_t>(value), 0, removed))
                    {
                        const auto oldValue = currentPlayer->activeSpellValues[activeSlot];
                        clearActiveSpell(*currentPlayer, activeSlot);
                        runtime.terminatePlayerSpell(user, currentPlayer, removed, oldValue, true);
                    }
                }
            }
            else if (areaTarget(spell))
            {
                silly();
            }
        }

        void NoTargetEffects::dispelCharm()
        {
            if (singleTarget(spell))
            {
                if (spell.durationAtCE != 0)
                {
                    selfDuration();
                    return;
                }
                displayCurrentPlayer(user, value);
                displayed = true;
                for (int activeSlot = 0; activeSlot < 10; ++activeSlot)
                {
                    if (!currentPlayer->activeSpells[activeSlot])
                    {
                        continue;
                    }
                    const auto *removed = runtime.getSpellData(currentPlayer->activeSpells[activeSlot]);
                    if (!removed)
                    {
                        clearActiveSpell(*currentPlayer, activeSlot);
                        continue;
                    }
                    bool terminated = false;
                    for (int abilitySlot = 0; !terminated && abilitySlot < 10; ++abilitySlot)
                    {
                        if (static_cast<std::uint16_t>(removed->abilityIds[abilitySlot] - 74) < 2)
                        {
                            const auto oldValue = currentPlayer->activeSpellValues[activeSlot];
                            clearActiveSpell(*currentPlayer, activeSlot);
                            runtime.terminatePlayerSpell(user, currentPlayer, removed, oldValue, true);
                            terminated = true;
                        }
                    }
                }
            }
            else if (areaTarget(spell))
            {
                silly();
            }
        }

        void NoTargetEffects::uncurse()
        {
            if (singleTarget(spell))
            {
                if (spell.durationAtCE != 0)
                {
                    silly();
                    return;
                }
                displayCurrentPlayer(user, value);
                displayed = true;
                const auto examine = [&](std::uint32_t number)
                {
                    const auto *item = runtime.getItemData(number);
                    if (!item)
                    {
                        return;
                    }
                    const auto minimumLevel = runtime.getItemAbilityValue(83, 0, item);
                    if (runtime.itemHasAbility(82, 0, item) || (minimumLevel > 0 && caster.level > minimumLevel))
                    {
                        runtime.removeArmour(user, item->name, true);
                    }
                };
                for (int wornSlot = 0; wornSlot < 20; ++wornSlot)
                {
                    if (currentPlayer->wornItems[wornSlot])
                    {
                        examine(currentPlayer->wornItems[wornSlot]);
                    }
                }
                if (currentPlayer->weaponHand)
                {
                    // TODO: native behavior: wornItems[20] reads the first two use words
                    // at +67c. Use explicit bytes without invoking C++ array-overrun UB.
                    const auto number =
                        static_cast<std::uint32_t>(static_cast<std::uint16_t>(currentPlayer->wornItemUsesAt67C[0])) |
                        (static_cast<std::uint32_t>(static_cast<std::uint16_t>(currentPlayer->wornItemUsesAt67C[1]))
                         << 16);
                    examine(number);
                }
            }
            else if (areaTarget(spell))
            {
                silly();
            }
        }

        void NoTargetEffects::statBuff(std::uint16_t PlayerRecord::*field)
        {
            if (singleTarget(spell))
            {
                if (spell.durationAtCE == 0)
                {
                    silly();
                    return;
                }
                if (!displayed && runtime.addCastSpellToUser(user, spell.number, spell.durationAtCE, value, &spell,
                                                             user, &caster, false) < 0)
                {
                    return;
                }
                displayed = true;
                caster.*field = addUnsigned16(caster.*field, value);
                runtime.calculateSecondaryStats(user, 2);
            }
            else if (areaTarget(spell))
            {
                silly();
            }
        }

        void NoTargetEffects::maximumHealthBuff()
        {
            if (singleTarget(spell))
            {
                if (spell.durationAtCE == 0)
                {
                    silly();
                    return;
                }
                if (!displayed && runtime.addCastSpellToUser(user, spell.number, spell.durationAtCE, value, &spell,
                                                             user, &caster, false) < 0)
                {
                    return;
                }
                displayed = true;
                caster.maximumHitPoints = addUnsigned16(caster.maximumHitPoints, value);
                caster.healthAtB0 = add16(caster.healthAtB0, value);
                runtime.calculateSecondaryStats(user, 2);
            }
            else if (areaTarget(spell))
            {
                silly();
            }
        }

        void NoTargetEffects::apply()
        {
            // 165 selector bytes at 00440ded select this tree; IDs above 164 use default.
            switch (spell.abilityIds[slot])
            {
            case 0:
            case 23:
            case 26:
            case 52:
            case 80:
            case 86:
            case 97:
            case 98:
            case 101:
            case 108:
            case 109:
            case 110:
            case 111:
            case 112:
            case 113:
            case 114:
            case 115:
            case 120:
            case 122:
            case 144:
            case 153:
                break;
            case 1:
                damage();
                break;
            case 6:
                silly();
                break;
            case 8:
                drainLife();
                break;
            case 11:
                energy();
                break;
            case 12:
                summon();
                break;
            case 15:
                if (singleTarget(spell))
                {
                    if (spell.durationAtCE == 0)
                    {
                        currentPlayer->spellCounterAtCE = add16(currentPlayer->spellCounterAtCE, value);
                        // TODO: native behavior: EDI (ability slot), not the caster terminal.
                        displayCurrentPlayer(slot, perTarget);
                        displayed = true;
                    }
                    else
                    {
                        selfDuration();
                    }
                }
                else if (areaTarget(spell) && spell.durationAtCE != 0)
                {
                    roomDuration();
                }
                break;
            case 16:
                if (singleTarget(spell))
                {
                    if (spell.durationAtCE == 0)
                    {
                        currentPlayer->spellCounterAtD0 = add16(currentPlayer->spellCounterAtD0, value);
                    }
                    else
                    {
                        selfDuration();
                    }
                }
                else if (areaTarget(spell) && spell.durationAtCE != 0)
                {
                    roomDuration();
                }
                break;
            case 17:
                charmDamage();
                break;
            case 18:
                heal();
                break;
            case 19:
                poison();
                break;
            case 20:
                cure();
                break;
            case 44:
                statBuff(&PlayerRecord::effectiveIntellect);
                break;
            case 45:
                statBuff(&PlayerRecord::effectiveWillpower);
                break;
            case 46:
                statBuff(&PlayerRecord::effectiveStrength);
                break;
            case 47:
                statBuff(&PlayerRecord::effectiveHealth);
                break;
            case 48:
                statBuff(&PlayerRecord::effectiveAgility);
                break;
            case 49:
                statBuff(&PlayerRecord::effectiveCharm);
                break;
            case 73:
                dispelAbility();
                break;
            case 81:
                dispelCharm();
                break;
            case 84:
                uncurse();
                break;
            case 88:
                maximumHealthBuff();
                break;
            case 140:
                globals.destinationRoom = static_cast<std::uint32_t>(value);
                break;
            case 141:
                globals.destinationMap = static_cast<std::uint32_t>(value);
                break;
            case 143:
                runtime.removeRoomItem(caster.roomNumber, caster.mapNumber, static_cast<std::uint32_t>(value));
                break;
            case 148:
                runtime.performTextBlockAsSpecialCommand(user, value);
                displayCurrentPlayer(user, value);
                displayed = true;
                break;
            case 150:
                mana();
                break;
            case 151:
                if (spell.durationAtCE == 0)
                {
                    chainedSpell = value;
                }
                break;
            case 161:
                if (spell.durationAtCE == 0)
                {
                    if (runtime.spellBashExits(user, room, (signed16(caster.spellCasting) - spell.difficultyAtC8) / 2))
                    {
                        displayCurrentPlayer(user, value);
                    }
                    displayed = true;
                }
                else
                {
                    silly();
                }
                break;
            case 164:
                chainChance = value;
                break;
            default:
                if (singleTarget(spell))
                {
                    if (spell.durationAtCE == 0)
                    {
                        silly();
                    }
                    else
                    {
                        selfDuration();
                    }
                }
                else if (areaTarget(spell))
                {
                    if (spell.durationAtCE == 0)
                    {
                        silly();
                    }
                    else
                    {
                        roomDuration();
                    }
                }
                break;
            }
        }

        void NoTargetEffects::relocate()
        {
            if (!globals.destinationRoom || !globals.destinationMap || !runtime.addonEnabled(globals.destinationMap))
            {
                return;
            }
            // Native EBX can still name the last visited player (or a missing record).
            // The caller's memory/record guarantees apply; do not substitute caster.name.
            if (!displayed)
            {
                displayCurrentPlayer(user, value);
            }
            caster.draggedUser = -1;
            if (spell.targetTypeAtCC == 13)
            {
                runtime.setPlayerRoom(user, globals.destinationRoom, globals.destinationMap, 0);
                for (int index = 0; index < 5; ++index)
                {
                    if (caster.groupMembersAt6AE[index] == -1 || !runtime.userInGame(caster.groupMembersAt6AE[index]))
                    {
                        caster.groupMembersAt6AE[index] = -1;
                        continue;
                    }
                    const auto *member = runtime.getPlayer(caster.groupMembersAt6AE[index]);
                    // Original missing-record branch also attempts relocation.
                    if (!member || ((member->followingUserAt6AA == caster.followingUserAt6AA ||
                                     member->followingUserAt6AA == user ||
                                     caster.groupMembersAt6AE[index] == caster.followingUserAt6AA) &&
                                    (caster.followingUserAt6AA != -1 || member->followingUserAt6AA != -1)))
                    {
                        runtime.setPlayerRoom(caster.groupMembersAt6AE[index], globals.destinationRoom,
                                              globals.destinationMap, 0);
                    }
                }
            }
            else
            {
                runtime.stopFollowing(user, -1);
                runtime.setPlayerRoom(user, globals.destinationRoom, globals.destinationMap, 0);
            }
        }

    } // namespace

    std::uint8_t cast_no_target(const SpellRecord *spellPointer, int casterUser, std::uint8_t mode,
                                NoTargetCastFrameResidue frameResidue, AutocombatState &autocombat,
                                NoTargetCastState &state, const NoTargetCastSettings &settings,
                                NoTargetCastRuntime &runtime)
    {
        // Native performs get_player even when the spell pointer is null.
        auto *caster = runtime.getPlayer(casterUser);
        auto *currentPlayer = caster;
        bool succeeded = false;
        bool hostileAbility = false;
        if (!spellPointer || !caster || !currentPlayer)
        {
            return 0;
        }
        const auto &spell = *spellPointer;
        const auto engage = [&] { runtime.engageAutocombat(casterUser, -1, 0xffffu, 1, spell.number); };
        const auto spendEnergy = [&] {
            caster->energyAtBA =
                static_cast<std::uint16_t>(caster->energyAtBA - static_cast<std::uint16_t>(spell.energyAtBC));
        };
        if (mode == 0 && runtime.checkConfusion(casterUser, caster))
        {
            if (autocombat.processing)
            {
                caster->energyAtBA = 0;
                engage();
            }
            return 0;
        }
        if (mode == 0 && (caster->healthAtB0 < 1 || (caster->flagsAt7C8 & 0x80)))
        {
            if (autocombat.processing)
            {
                runtime.displayAutocombatBroken(casterUser, false);
            }
            return 0;
        }
        runtime.clearSpellToldFlags();
        if (mode == 0 && runtime.userHasAbility(79, -1, caster))
        {
            runtime.append(text::red);
            runtime.append(text::spellFails);
            runtime.tell_user(casterUser);
            if (autocombat.processing)
            {
                caster->energyAtBA = 0;
                engage();
            }
            return 0;
        }
        const auto *playerClass = runtime.getClassData(caster->classId);
        if (!playerClass)
        {
            return 0;
        }
        if (playerClass->magicType == 5 && mode == 0 && runtime.userHasAbility(159, -1, caster))
        {
            runtime.append(text::red);
            runtime.append(text::powerFails);
            runtime.tell_user(casterUser);
            if (autocombat.processing)
            {
                caster->energyAtBA = 0;
                engage();
            }
            return 0;
        }
        auto *room = runtime.getRoomData(caster->roomNumber, caster->mapNumber);
        if (!room)
        {
            return 0;
        }
        state.destinationRoom = 0;
        state.destinationMap = 0;
        if (settings.combatRoomPolicy != 2 &&
            (spell.typeAtC4 == 1 || spell.typeAtC4 == 0 || spell.typeAtC4 == 2 ||
             runtime.spellHasAbility(52, 0, &spell)) &&
            (room->flagsAt564 & 1) && runtime.diagnosticMode(casterUser) == 0)
        {
            runtime.append(text::clearLine);
            if (!runtime.displayProtectedReason(caster))
            {
                runtime.append(text::protectedGuilt);
                runtime.tell_user(casterUser);
            }
            if (static_cast<std::uint16_t>(spell.energyAtBC) <= caster->energyAtBA)
            {
                spendEnergy();
            }
            return 0;
        }
        if (!singleTarget(spell) && !areaTarget(spell))
        {
            runtime.append(text::clearLine);
            runtime.append(text::red);
            runtime.append(text::targetRequired);
            runtime.tell_user(casterUser);
            return 0;
        }
        if (mode != 2)
        {
            caster->flagsAt6F4 &= 0xfbfb;
            caster->movementBlockAt5F6 = 0;
        }
        int playerCount = 0;
        int monsterCount = 0;
        std::uint8_t targetFlags = 0; // count_valid_targets writes this output
        const auto targetCount =
            runtime.countValidTargets(&spell, caster, &playerCount, &monsterCount, casterUser, &targetFlags);
        if (targetCount == 0)
        {
            runtime.append(text::noTargets);
            runtime.tell_user(casterUser);
            return 0;
        }
        if (mode == 0)
        {
            if (spell.typeAtC4 < 3)
            {
                if (!arenaExempt(*room, settings) && (targetFlags & 1) && !(targetFlags & 2))
                {
                    const bool announce = !autocombat.processing && spell.durationAtCE == 0;
                    if (runtime.addEvilWarningsToRoom(&spell, casterUser, announce))
                    {
                        return 0;
                    }
                }
                if (!autocombat.processing && spell.durationAtCE == 0)
                {
                    runtime.append(text::combatColour);
                    runtime.append(text::combatEngaged);
                    runtime.tell_user(casterUser);
                    runtime.append(text::combatColour);
                    runtime.append(formatText(text::attackEveryone, caster->name));
                    runtime.tellRoom(caster->mapNumber, caster->roomNumber, casterUser, -1, 0, 1, 1, 0xff);
                    caster->energyAtBA = 0;
                    engage();
                    return 1;
                }
            }
        }
        else
        {
            if (spell.requiredMagicType && (playerClass->magicType != spell.requiredMagicType ||
                                            playerClass->magicLevel < spell.requiredMagicLevel))
            {
                return 0;
            }
            succeeded = true;
            if (spell.typeAtC4 < 3 && !arenaExempt(*room, settings) && (targetFlags & 1) && !(targetFlags & 2))
            {
                hostileAbility = true;
                if (runtime.addEvilWarningsToRoom(&spell, casterUser, true))
                {
                    return 0;
                }
            }
        }
        if (playerClass->magicType == 5)
        {
            succeeded = true;
        }
        // These gates also apply to nonzero input modes in the original method.
        if (caster->energyAtBA < static_cast<std::uint16_t>(spell.energyAtBC) || caster->currentMana < spell.manaAtF0 ||
            caster->level < spell.requiredLevel)
        {
            if (!autocombat.processing)
            {
                runtime.append(text::resourceColour);
                if (caster->energyAtBA < static_cast<std::uint16_t>(spell.energyAtBC))
                {
                    runtime.append(formatText(text::alreadyThisRound,
                                              playerClass->magicType == 5 ? text::invokedPower : text::castSpell));
                    runtime.tell_user(casterUser); // energy rejection flushes twice
                }
                else if (caster->currentMana < spell.manaAtF0)
                {
                    runtime.append(formatText(text::notEnoughResource,
                                              playerClass->magicType == 5 ? text::kaiResource : text::manaResource));
                }
                else if (caster->level < spell.requiredLevel)
                {
                    runtime.append(text::levelTooLow);
                }
                runtime.tell_user(casterUser);
            }
            else
            {
                if (static_cast<std::uint16_t>(spell.energyAtBC) <= caster->energyAtBA)
                {
                    spendEnergy();
                }
                if (caster->currentMana < spell.manaAtF0)
                {
                    caster->energyAtBA = 0;
                }
                engage();
            }
            return 0;
        }
        const auto successRoll = runtime.genrdn(0, 100); // occurs before material consumption
        for (int abilitySlot = 0; abilitySlot < 10; ++abilitySlot)
        {
            if (spell.abilityIds[abilitySlot] == 52)
            {
                hostileAbility = true;
                if (!arenaExempt(*room, settings) && (targetFlags & 1) && !(targetFlags & 2) &&
                    runtime.addEvilWarningsToRoom(&spell, casterUser, true))
                {
                    return 0;
                }
            }
            else if (spell.abilityIds[abilitySlot] == 163 &&
                     !runtime.consumeSpellMaterialComponent(caster, casterUser, &spell,
                                                            spell.abilityValues[abilitySlot]))
            {
                return 0;
            }
        }
        if (mode == 0)
        {
            if (spell.typeAtC4 >= 3)
            {
                if (!(caster->flagsAt700 & 4))
                {
                    runtime.append(formatText(text::alreadyThisRound,
                                              playerClass->magicType == 5 ? text::invokedPower : text::castSpell));
                    runtime.tell_user(casterUser);
                    return 0;
                }
                caster->flagsAt700 &= 0xfffb;
            }
            if (spell.difficultyAtC8 >= 200 ||
                successRoll < std::min<int>(signed16(caster->spellCasting) + spell.difficultyAtC8, 98))
            {
                succeeded = true;
            }
            // A failed roll does not clear a class-5 success already established above.
        }

        NoTargetEffects effects{spell,   casterUser,   *caster,     currentPlayer, room,          state,
                                runtime, frameResidue, playerCount, targetFlags,   hostileAbility};
        if (!succeeded)
        {
            runtime.append(text::failureColour);
            runtime.append(formatText(text::castFailed, spell.name));
            runtime.prfPrompt(casterUser);
            runtime.tell_user(casterUser);
            runtime.append(text::failureColour);
            runtime.append(formatText(text::roomCastFailed, caster->name, spell.name));
            runtime.tellRoom(caster->mapNumber, caster->roomNumber, casterUser, -1, 10, 1, 1, 0xff);
            spendEnergy();
            caster->currentMana = sub16(caster->currentMana, std::max(0, spell.manaAtF0 / 2));
        }
        else
        {
            spendEnergy();
            caster->currentMana = sub16(caster->currentMana, std::max<int>(0, spell.manaAtF0));
            const auto level = spell.durationLevelCapAtA2 < 1 || caster->level <= spell.durationLevelCapAtA2
                                   ? static_cast<std::int32_t>(caster->level)
                                   : static_cast<std::int32_t>(spell.durationLevelCapAtA2);
            const auto maximumIncrease = spell.levelsPerMaximumIncreaseAtF3 == 0
                                             ? 0
                                             : spell.maximumIncreaseAtF2 * level / spell.levelsPerMaximumIncreaseAtF3;
            const auto minimumIncrease = spell.levelsPerMinimumIncreaseAtF7 == 0
                                             ? 0
                                             : spell.minimumIncreaseAtF6 * level / spell.levelsPerMinimumIncreaseAtF7;
            const auto maximum = spell.maximumValueAtC2 + maximumIncrease;
            const auto minimum = std::min<int>(spell.minimumValueAtC0 + minimumIncrease, maximum);
            effects.originalRoll = add32(runtime.genrdn(0, maximum - minimum + 1), minimum);
            effects.dividedRoll = effects.originalRoll;
            if (spell.targetTypeAtCC != 11 && spell.targetTypeAtCC != 12 && spell.targetTypeAtCC != 13)
            {
                effects.dividedRoll = effects.originalRoll / targetCount;
            }
            if (runtime.diagnosticMode(casterUser) == 1)
            {
                runtime.append(
                    formatText(text::rollDiagnostic, minimum, maximum, static_cast<int>(spell.minimumValueAtC0),
                               static_cast<int>(spell.maximumValueAtC2), effects.originalRoll, effects.dividedRoll));
                runtime.tell_user(casterUser);
            }
            if (effects.removeNamedSpells())
            {
                return 1;
            }
            for (effects.slot = 0; effects.slot < 10; ++effects.slot)
            {
                effects.value = effects.originalRoll;
                effects.perTarget = effects.dividedRoll;
                if (spell.abilityValues[effects.slot] != 0)
                {
                    effects.value = spell.abilityValues[effects.slot];
                    effects.perTarget = spell.abilityValues[effects.slot];
                }
                if (runtime.diagnosticMode(casterUser) == 1 && spell.abilityIds[effects.slot] < 191 &&
                    spell.abilityIds[effects.slot] != 0)
                {
                    runtime.append(text::clearLine);
                    runtime.append(formatText(text::abilityDiagnostic,
                                              runtime.abilityName(spell.abilityIds[effects.slot]), effects.value,
                                              effects.perTarget));
                    runtime.tell_user(casterUser);
                }
                effects.apply();
            }
            effects.relocate();
        }
        runtime.updateRoomUsersStats(&spell, casterUser);
        if (effects.chainedSpell != 0 && runtime.genrdn(0, 100) < effects.chainChance)
        {
            auto *next = runtime.allocateSpell(static_cast<std::uint32_t>(effects.chainedSpell));
            cast_no_target(next, casterUser, mode, runtime.nestedCastFrameResidue(), autocombat, state, settings,
                           runtime);
            runtime.freeSpell(next);
        }
        runtime.calculateSecondaryStats(casterUser, 2);
        if (autocombat.processing)
        {
            if (caster->currentMana < spell.manaAtF0)
            {
                caster->energyAtBA = 0;
            }
            engage();
        }
        return 1;
    }

} // namespace wccmmud
