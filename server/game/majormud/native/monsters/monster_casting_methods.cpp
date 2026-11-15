#include "monster_casting_methods.hpp"

#include "spell_effect_methods.hpp"
#include "target_filter_methods.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto kMonsterCastPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                            "\x1b[[\x1b[0;36m| \b \b \b \b]";

        template <typename... Args> std::string formatNative(std::string_view format, Args... args)
        {
            const std::string owned(format);
            const int length = std::snprintf(nullptr, 0, owned.c_str(), args...);
            if (length <= 0)
            {
                return {};
            }
            std::string result(static_cast<std::size_t>(length), '\0');
            std::snprintf(result.data(), result.size() + 1, owned.c_str(), args...);
            return result;
        }

        std::string boundedText(const char *text, std::size_t capacity)
        {
            std::size_t length = 0;
            while (length < capacity && text[length] != '\0')
            {
                ++length;
            }
            return std::string(text, length);
        }

        std::int16_t signedWord(std::uint16_t bits)
        {
            std::int16_t result = 0;
            std::memcpy(&result, &bits, sizeof result);
            return result;
        }

        std::int16_t addSignedWord(std::int16_t value, std::int32_t amount)
        {
            auto bits = static_cast<std::uint16_t>(value);
            bits = static_cast<std::uint16_t>(bits + static_cast<std::uint16_t>(amount));
            return signedWord(bits);
        }

        std::int16_t subtractSignedWord(std::int16_t value, std::int32_t amount)
        {
            auto bits = static_cast<std::uint16_t>(value);
            bits = static_cast<std::uint16_t>(bits - static_cast<std::uint16_t>(amount));
            return signedWord(bits);
        }

        std::uint16_t addUnsignedWord(std::uint16_t value, std::int32_t amount)
        {
            return static_cast<std::uint16_t>(value + static_cast<std::uint16_t>(amount));
        }

        std::uint16_t subtractUnsignedWord(std::uint16_t value, std::int32_t amount)
        {
            return static_cast<std::uint16_t>(value - static_cast<std::uint16_t>(amount));
        }

        void addEffectiveStatistic(PlayerRecord &player, std::uint16_t ability, std::int32_t value)
        {
            switch (ability)
            {
            case 44:
                player.effectiveIntellect = addUnsignedWord(player.effectiveIntellect, value);
                break;
            case 45:
                player.effectiveWillpower = addUnsignedWord(player.effectiveWillpower, value);
                break;
            case 46:
                player.effectiveStrength = addUnsignedWord(player.effectiveStrength, value);
                break;
            case 47:
                player.effectiveHealth = addUnsignedWord(player.effectiveHealth, value);
                break;
            case 48:
                player.effectiveAgility = addUnsignedWord(player.effectiveAgility, value);
                break;
            case 49:
                player.effectiveCharm = addUnsignedWord(player.effectiveCharm, value);
                break;
            default:
                break;
            }
        }

        bool isDirectPlayerTarget(std::int16_t targetType)
        {
            return targetType == 0 || targetType == 2 || targetType == 6 || targetType == 8;
        }

        bool isDirectOrSelfPlayerTarget(std::int16_t targetType)
        {
            return isDirectPlayerTarget(targetType) || targetType == 1;
        }

        void spendFailedCastEnergy(MonsterRecord &caster, std::int32_t energyCost)
        {
            if (energyCost == 0)
            {
                return;
            }
            const auto amount = std::max<std::int32_t>(1, energyCost / 2);
            caster.energyAt16 = subtractUnsignedWord(caster.energyAt16, amount);
        }

        bool damagePlayerFromMonsterSpell(int targetUser, PlayerRecord &target, MonsterRecord &caster,
                                          const SpellRecord &spell, std::int32_t actualDamage,
                                          std::int32_t displayedValue, MonsterTargetCastRuntime &runtime)
        {
            target.healthAtB0 = subtractSignedWord(target.healthAtB0, actualDamage);
            runtime.monsterDisplaySpellSuccess(targetUser, spell, caster, target.name, displayedValue);
            if (runtime.checkKillUser(target, targetUser) != 0)
            {
                runtime.distributeExperience(-1, 0, targetUser, 0xffff, caster.roomNumber, caster.mapNumber);
                return true;
            }
            if (target.healthAtB0 < 1 && static_cast<std::int32_t>(target.healthAtB0) + actualDamage > 0)
            {
                knock_player_down(-1, &target, runtime, runtime);
            }
            return false;
        }

    } // namespace

    // 00427cc3. The first random roll occurs before any pointer validation. The
    // original routine also reloads its cached spell only at three explicit
    // points; later nested lookups deliberately retain the DLL's cache behavior.
    int monster_cast(MonsterRecord *caster, const KnownMonsterRecord *known, int attackProfile, int targetUser,
                     PlayerRecord *target, std::uint32_t explicitSpellId, MonsterTargetCastRuntime &runtime)
    {
        const auto castRoll = runtime.genrdn(0, 100);
        bool durationAdded = false;
        std::int32_t resistanceAbility = 0;
        if (!caster || !known || !target)
        {
            return 0;
        }
        if (!runtime.get_room_data(caster->roomNumber, caster->mapNumber))
        {
            return 0;
        }

        const auto requestedSpell = attackProfile == -1
                                        ? explicitSpellId
                                        : static_cast<std::uint32_t>(known->attackAccuracyOrSpellAt12E[attackProfile]);
        auto *spell = runtime.get_spell_data(requestedSpell);
        if (!spell)
        {
            return 0;
        }
        const auto spellNumber = spell->number;

        std::uint32_t destinationRoom = 0; // native global 00480eb0
        std::uint32_t destinationMap = 0;  // native global 00480eb4
        const auto castChance =
            attackProfile == -1 ? 100 : static_cast<std::int32_t>(known->attackMinimumDamageAt13E[attackProfile]);

        if (!isDirectPlayerTarget(spell->targetTypeAtCC))
        {
            // Profile -1 intentionally aliases the preceding word, exactly as
            // attackMaximumDamageAt148[-1] does in the DLL.
            const auto castLevel = attackProfile == -1
                                       ? static_cast<std::int32_t>(known->attackMinimumDamageAt13E[4])
                                       : static_cast<std::int32_t>(known->attackMaximumDamageAt148[attackProfile]);
            return runtime.monsterCastArea(*caster, *known, attackProfile, spellNumber, castLevel);
        }

        target->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        target->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        const auto energyCost =
            attackProfile == -1 ? 0 : static_cast<std::int32_t>(known->attackEnergyAt190[attackProfile]);
        runtime.stopUsersExit(targetUser);

        const auto requiredLevel = spell->requiredLevel;
        bool resisted = runtime.get_user_ability_value(0x8b, -1, target, 0, nullptr) > requiredLevel;
        if (spell->number != spellNumber)
        {
            spell = runtime.get_spell_data(spellNumber);
        }

        const bool castSucceeded = castRoll < castChance;
        if (energyCost <= static_cast<std::int32_t>(caster->energyAt16))
        {
            if (worn_item_has_ability(target, spell->number, runtime))
            {
                resisted = true;
            }
            else
            {
                const auto resistanceType = static_cast<std::uint8_t>(spell->resistanceTypeAtC6);
                bool canResist = resistanceType == 2;
                if (!canResist)
                {
                    const bool hasResistanceAbility = runtime.userHasAbility(0x33, -1, target);
                    canResist = hasResistanceAbility && resistanceType == 1;
                }
                if (canResist && castSucceeded)
                {
                    const auto resistanceRoll = runtime.genrdn(1, 100);
                    const auto threshold = std::min<std::int32_t>(target->magicResistanceCopy / 2, 97);
                    if (resistanceRoll <= threshold)
                    {
                        resisted = true;
                    }
                }
            }
            if (spell->number != spellNumber)
            {
                spell = runtime.get_spell_data(spellNumber);
            }

            const auto casterName = boundedText(caster->name, sizeof caster->name);
            const auto targetName = boundedText(target->name, sizeof target->name);
            const auto spellName = boundedText(spell->name, sizeof spell->name);
            if (resisted)
            {
                runtime.append(kMonsterCastPrefix);
                runtime.append(formatNative("You resisted %s's cast of %s.\r", casterName.c_str(), spellName.c_str()));
                runtime.prfPrompt(targetUser);
                runtime.tell_user(targetUser);
                runtime.append(kMonsterCastPrefix);
                runtime.append(formatNative("%s resisted %s's cast of %s.\r", targetName.c_str(), casterName.c_str(),
                                            spellName.c_str()));
                runtime.tell_room(caster->mapNumber, caster->roomNumber, -1, targetUser, 10, 1, 1, 0xff);
                spendFailedCastEnergy(*caster, energyCost);
                caster->dirty = 1;
            }
            else if (!castSucceeded)
            {
                runtime.append(kMonsterCastPrefix);
                runtime.append(formatNative("The %s attempted to cast %s at you, but failed.\r", casterName.c_str(),
                                            spellName.c_str()));
                runtime.prfPrompt(targetUser);
                runtime.tell_user(targetUser);
                runtime.append(kMonsterCastPrefix);
                runtime.append(formatNative("The %s attempted to cast %s at %s, but failed.\r", casterName.c_str(),
                                            spellName.c_str(), targetName.c_str()));
                runtime.tell_room(caster->mapNumber, caster->roomNumber, -1, targetUser, 10, 1, 1, 0xff);
                spendFailedCastEnergy(*caster, energyCost);
                caster->dirty = 1;
            }
            else
            {
                if (spell->typeAtC4 < 3)
                {
                    std::uint32_t ability = 0;
                    switch (spell->modifierTypeAtD0)
                    {
                    case 0:
                        ability = 3;
                        break;
                    case 1:
                        ability = 5;
                        break;
                    case 2:
                        ability = 0x41;
                        break;
                    case 3:
                        ability = 0x42;
                        break;
                    case 5:
                        ability = 0x93;
                        break;
                    case 6:
                        ability = 0x15;
                        break;
                    default:
                        break;
                    }
                    if (ability != 0)
                    {
                        resistanceAbility = runtime.get_user_ability_value(ability, -1, target, 0, nullptr);
                    }
                }
                if (spell->number != spellNumber)
                {
                    spell = runtime.get_spell_data(spellNumber);
                }

                caster->dirty = 1;
                caster->energyAt16 = subtractUnsignedWord(caster->energyAt16, energyCost);
                const auto castLevel =
                    attackProfile == -1 ? 0 : static_cast<std::int32_t>(known->attackMaximumDamageAt148[attackProfile]);
                const auto maximumIncrease =
                    spell->levelsPerMaximumIncreaseAtF3 == 0 || attackProfile == -1
                        ? 0
                        : castLevel * spell->maximumIncreaseAtF2 / spell->levelsPerMaximumIncreaseAtF3;
                const auto minimumIncrease =
                    spell->levelsPerMinimumIncreaseAtF7 == 0 || attackProfile == -1
                        ? 0
                        : castLevel * spell->minimumIncreaseAtF6 / spell->levelsPerMinimumIncreaseAtF7;
                const auto maximum = static_cast<std::int32_t>(spell->maximumValueAtC2) + maximumIncrease;
                const auto minimum =
                    std::min(static_cast<std::int32_t>(spell->minimumValueAtC0) + minimumIncrease, maximum);
                const auto baseValue = runtime.genrdn(0, maximum - minimum + 1) + minimum;
                auto rounds = static_cast<std::int32_t>(spell->durationAtCE);
                if (spell->levelsPerDurationIncreaseAtF9 != 0 && attackProfile != -1)
                {
                    rounds += (castLevel / spell->levelsPerDurationIncreaseAtF9) * spell->durationIncreaseAtF8;
                }

                const auto addDuration = [&](std::int32_t value, bool replaceWithStronger)
                {
                    if (!durationAdded)
                    {
                        const int result =
                            monster_add_cast_spell_to_user(targetUser, spell->number, static_cast<std::int16_t>(rounds),
                                                           value, spell, caster, replaceWithStronger, runtime, runtime);
                        if (result < 0)
                        {
                            caster->energyAt16 = addUnsignedWord(caster->energyAt16, energyCost);
                            return false;
                        }
                    }
                    durationAdded = true;
                    return true;
                };

                for (std::size_t slot = 0; slot < 10; ++slot)
                {
                    auto value = ((100 - resistanceAbility) * baseValue) / 100;
                    if (spell->abilityValues[slot] != 0)
                    {
                        value = spell->abilityValues[slot];
                    }
                    const auto targetType = spell->targetTypeAtCC;
                    const auto ability = spell->abilityIds[slot];
                    switch (ability)
                    {
                    case 0:
                    case 6:
                    case 23:
                    case 26:
                    case 52:
                        break;

                    case 1:
                        if (isDirectPlayerTarget(targetType))
                        {
                            if (rounds == 0)
                            {
                                if (damagePlayerFromMonsterSpell(targetUser, *target, *caster, *spell, value, value,
                                                                 runtime))
                                {
                                    return 2;
                                }
                            }
                            else if (!addDuration(value, true))
                            {
                                return 0;
                            }
                        }
                        break;

                    default:
                        if (isDirectPlayerTarget(targetType) && rounds != 0 && !addDuration(value, true))
                        {
                            return 0;
                        }
                        break;

                    case 8:
                        if (isDirectPlayerTarget(targetType) && rounds == 0)
                        {
                            target->healthAtB0 = subtractSignedWord(target->healthAtB0, value);
                            caster->currentHealthAt18 = addSignedWord(caster->currentHealthAt18, value);
                            if (caster->currentHealthAt18 > known->maximumHitPointsAt78)
                            {
                                caster->currentHealthAt18 = known->maximumHitPointsAt78;
                            }
                            runtime.monsterDisplaySpellSuccess(targetUser, *spell, *caster, target->name, value);
                            if (runtime.checkKillUser(*target, targetUser) != 0)
                            {
                                runtime.distributeExperience(-1, 0, targetUser, 0xffff, caster->roomNumber,
                                                             caster->mapNumber);
                                return 2;
                            }
                            if (target->healthAtB0 < 1 && static_cast<std::int32_t>(target->healthAtB0) + value > 0)
                            {
                                knock_player_down(-1, target, runtime, runtime);
                            }
                        }
                        break;

                    case 11:
                        if (isDirectPlayerTarget(targetType))
                        {
                            if (rounds == 0)
                            {
                                target->energyAtBA = addUnsignedWord(target->energyAtBA, value);
                                runtime.monsterDisplaySpellSuccess(targetUser, *spell, *caster, target->name, value);
                            }
                            else if (!addDuration(value, true))
                            {
                                return 0;
                            }
                        }
                        break;

                    case 12:
                        if (isDirectPlayerTarget(targetType) && rounds == 0)
                        {
                            if (!durationAdded)
                            {
                                runtime.monsterDisplaySpellSuccess(-1, *spell, *caster, "everyone", value);
                            }
                            const auto generated =
                                runtime.generateMonster(caster->roomNumber, caster->mapNumber, -1, value,
                                                        known->generationAt5C, known->generationAt5C, -1, 0, true);
                            if (generated != 0)
                            {
                                if (auto *monster = runtime.getMonsterForUpdate(generated))
                                {
                                    // TODO: fix (native behavior): the DLL uses
                                    // strcpy and can overrun ownerName when the
                                    // player record is missing its terminator.
                                    std::strcpy(monster->ownerName, target->name);
                                    monster->attackBlockAt116 = 0;
                                    monster->dirty = 1;
                                }
                            }
                        }
                        break;

                    case 15:
                        if (isDirectPlayerTarget(targetType))
                        {
                            if (rounds == 0)
                            {
                                target->spellCounterAtCE = addSignedWord(target->spellCounterAtCE, value);
                            }
                            else if (!addDuration(value, true))
                            {
                                return 0;
                            }
                        }
                        break;

                    case 16:
                        if (isDirectPlayerTarget(targetType))
                        {
                            if (rounds == 0)
                            {
                                target->spellCounterAtD0 = addSignedWord(target->spellCounterAtD0, value);
                            }
                            else if (!addDuration(value, true))
                            {
                                return 0;
                            }
                        }
                        break;

                    case 17:
                        if (isDirectPlayerTarget(targetType))
                        {
                            std::int32_t reduction = 0;
                            const bool protectedResistance = runtime.userHasAbility(0x33, -1, target);
                            if (!protectedResistance)
                            {
                                if (target->magicResistanceCopy > 50)
                                {
                                    reduction = (target->magicResistanceCopy - 50) / 2;
                                }
                                reduction = std::min<std::int32_t>(reduction, 50);
                            }
                            else
                            {
                                reduction = target->magicResistanceCopy / 2;
                                reduction = std::min<std::int32_t>(reduction, 75);
                            }
                            std::int32_t damage = 0;
                            if (reduction == 0)
                            {
                                if (!runtime.userHasAbility(0x33, -1, target))
                                {
                                    damage = value + value * (50 - target->magicResistanceCopy) / 100;
                                }
                                else
                                {
                                    damage = value;
                                }
                            }
                            else
                            {
                                damage = value - value * reduction / 100;
                            }
                            if (damagePlayerFromMonsterSpell(targetUser, *target, *caster, *spell, damage, value,
                                                             runtime))
                            {
                                return 2;
                            }
                        }
                        break;

                    case 18:
                        if (isDirectPlayerTarget(targetType))
                        {
                            if (rounds == 0)
                            {
                                const auto maximumHealth = signedWord(target->maximumHitPoints);
                                const auto actual =
                                    maximumHealth < static_cast<std::int32_t>(target->healthAtB0) + value
                                        ? maximumHealth - target->healthAtB0
                                        : value;
                                target->healthAtB0 = addSignedWord(target->healthAtB0, actual);
                                runtime.monsterDisplaySpellSuccess(targetUser, *spell, *caster, target->name, actual);
                            }
                            else if (!addDuration(value, true))
                            {
                                return 0;
                            }
                        }
                        break;

                    case 19:
                        if (isDirectPlayerTarget(targetType) && !runtime.userHasAbility(0x15, -1, target))
                        {
                            if (rounds == 0)
                            {
                                if (target->spellStateAtBE < value)
                                {
                                    target->spellStateAtBE = static_cast<std::int16_t>(value);
                                }
                                runtime.monsterDisplaySpellSuccess(targetUser, *spell, *caster, target->name, value);
                            }
                            else
                            {
                                if (!addDuration(value, true))
                                {
                                    return 0;
                                }
                                if (target->spellStateAtBE < value)
                                {
                                    target->spellStateAtBE = static_cast<std::int16_t>(value);
                                }
                            }
                        }
                        break;

                    case 20:
                        if (isDirectPlayerTarget(targetType))
                        {
                            if (rounds == 0)
                            {
                                terminate_first_duration_six_spell(targetUser, target, runtime, runtime);
                                target->spellStateAtBE = subtractSignedWord(target->spellStateAtBE, value);
                                runtime.monsterDisplaySpellSuccess(targetUser, *spell, *caster, target->name, value);
                            }
                            else if (!addDuration(value, true))
                            {
                                return 0;
                            }
                        }
                        break;

                    case 44:
                    case 45:
                    case 46:
                    case 47:
                    case 48:
                    case 49:
                        if (isDirectOrSelfPlayerTarget(targetType) && rounds != 0)
                        {
                            if (!addDuration(value, false))
                            {
                                return 0;
                            }
                            addEffectiveStatistic(*target, ability, value);
                            runtime.calculateSecondaryStats(targetUser, 2);
                        }
                        break;

                    case 73:
                        if (isDirectPlayerTarget(targetType) && rounds == 0)
                        {
                            runtime.monsterDisplaySpellSuccess(targetUser, *spell, *caster, target->name, value);
                            for (std::size_t activeSlot = 0; activeSlot < 10; ++activeSlot)
                            {
                                if (target->activeSpells[activeSlot] == 0)
                                {
                                    continue;
                                }
                                const auto *active = runtime.get_spell_data(target->activeSpells[activeSlot]);
                                if (!active)
                                {
                                    target->activeSpells[activeSlot] = 0;
                                    target->activeSpellValues[activeSlot] = 0;
                                    target->activeSpellRounds[activeSlot] = 0;
                                    continue;
                                }
                                const auto activeValue = target->activeSpellValues[activeSlot];
                                target->activeSpells[activeSlot] = 0;
                                target->activeSpellValues[activeSlot] = 0;
                                target->activeSpellRounds[activeSlot] = 0;
                                runtime.terminatePlayerSpell(targetUser, *target, *active, activeValue, true);
                            }
                        }
                        break;

                    case 81:
                        if (isDirectPlayerTarget(targetType) && rounds == 0)
                        {
                            runtime.monsterDisplaySpellSuccess(targetUser, *spell, *caster, target->name, value);
                            for (std::size_t activeSlot = 0; activeSlot < 10; ++activeSlot)
                            {
                                if (target->activeSpells[activeSlot] == 0)
                                {
                                    continue;
                                }
                                const auto *active = runtime.get_spell_data(target->activeSpells[activeSlot]);
                                if (!active)
                                {
                                    target->activeSpells[activeSlot] = 0;
                                    target->activeSpellValues[activeSlot] = 0;
                                    target->activeSpellRounds[activeSlot] = 0;
                                    continue;
                                }
                                bool removed = false;
                                for (const auto activeAbility : active->abilityIds)
                                {
                                    if (activeAbility != 74 && activeAbility != 75)
                                    {
                                        continue;
                                    }
                                    const auto activeValue = target->activeSpellValues[activeSlot];
                                    target->activeSpells[activeSlot] = 0;
                                    target->activeSpellValues[activeSlot] = 0;
                                    target->activeSpellRounds[activeSlot] = 0;
                                    runtime.terminatePlayerSpell(targetUser, *target, *active, activeValue, true);
                                    removed = true;
                                    break;
                                }
                                (void)removed;
                            }
                        }
                        break;

                    case 84:
                        if ((targetType == 1 || targetType == 2 || targetType == 6) && rounds == 0)
                        {
                            for (std::size_t itemSlot = 0; itemSlot < 20; ++itemSlot)
                            {
                                const auto itemNumber = target->wornItems[itemSlot];
                                if (itemNumber == 0)
                                {
                                    continue;
                                }
                                const auto *item = runtime.get_item_data(itemNumber);
                                if (!item || get_item_ability_value(0x52, 0, item, runtime) == 0)
                                {
                                    continue;
                                }
                                runtime.removeArmour(targetUser, item->name, true);
                            }
                        }
                        break;

                    case 88:
                        if (isDirectOrSelfPlayerTarget(targetType) && rounds != 0)
                        {
                            if (!addDuration(value, false))
                            {
                                return 0;
                            }
                            target->maximumHitPoints = addUnsignedWord(target->maximumHitPoints, value);
                            target->healthAtB0 = addSignedWord(target->healthAtB0, value);
                            runtime.calculateSecondaryStats(targetUser, 2);
                        }
                        break;

                    case 95:
                        if (isDirectPlayerTarget(targetType) && spell->durationAtCE == 0)
                        {
                            value = target->healthAtB0 < 0 ? -runtime.deathHealthThreshold()
                                                           : static_cast<std::int32_t>(target->healthAtB0) -
                                                                 runtime.deathHealthThreshold() + 1;
                            if (damagePlayerFromMonsterSpell(targetUser, *target, *caster, *spell, value, value,
                                                             runtime))
                            {
                                return 2;
                            }
                        }
                        break;

                    case 140:
                        destinationRoom = static_cast<std::uint32_t>(value);
                        break;
                    case 141:
                        destinationMap = static_cast<std::uint32_t>(value);
                        break;
                    case 143:
                        runtime.removeItemFromRoom(caster->roomNumber, caster->mapNumber,
                                                   static_cast<std::uint32_t>(value));
                        break;
                    case 148:
                        runtime.performTextBlockAsSpecialCommand(targetUser, value);
                        break;

                    case 150:
                        if (isDirectPlayerTarget(targetType))
                        {
                            if (rounds == 0)
                            {
                                std::int32_t actual = value;
                                if (value < 1)
                                {
                                    if (static_cast<std::int32_t>(target->currentMana) + value < 0)
                                    {
                                        actual = -target->currentMana;
                                    }
                                }
                                else if (target->maximumMana < static_cast<std::int32_t>(target->currentMana) + value)
                                {
                                    actual = static_cast<std::int32_t>(target->maximumMana) - target->currentMana;
                                }
                                target->currentMana = addSignedWord(target->currentMana, actual);
                                runtime.monsterDisplaySpellSuccess(targetUser, *spell, *caster, target->name, actual);
                            }
                            else if (!addDuration(value, true))
                            {
                                return 0;
                            }
                        }
                        break;
                    }
                }

                if (destinationRoom != 0 && destinationMap != 0 && runtime.destinationMapAvailable(destinationMap))
                {
                    target->draggedUser = -1;
                    runtime.stopFollowing(targetUser, -1);
                    runtime.setPlayerRoom(targetUser, destinationRoom, destinationMap, false);
                }
            }
        }

        runtime.calculateSecondaryStats(targetUser, 2);
        return 1;
    }

    namespace
    {

        bool isMonsterSelfAreaTarget(std::int16_t targetType)
        {
            return targetType == 1 || targetType == 2 || targetType == 4 || targetType == 6;
        }

        bool isPlayerAreaTarget(std::int16_t targetType)
        {
            return targetType == 3 || targetType == 5 || targetType == 9 || targetType == 10 || targetType == 11 ||
                   targetType == 12 || targetType == 13;
        }

        bool isAreaDamageTarget(std::int16_t targetType)
        {
            return targetType == 5 || targetType == 10 || targetType == 13;
        }

        bool isIgnoredAreaAbility(std::uint16_t ability)
        {
            switch (ability)
            {
            case 0:
            case 6:
            case 15:
            case 16:
            case 23:
            case 26:
            case 44:
            case 45:
            case 46:
            case 47:
            case 48:
            case 49:
            case 52:
            case 73:
            case 80:
            case 81:
            case 84:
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
            case 148:
            case 153:
                return true;
            default:
                return false;
            }
        }

        std::int32_t scaleAreaPlayerValue(const SpellRecord &spell, PlayerRecord &player, std::int32_t value,
                                          MonsterAreaCastRuntime &runtime)
        {
            if (spell.typeAtC4 >= 3)
            {
                return value;
            }
            std::uint32_t ability = 0;
            switch (spell.modifierTypeAtD0)
            {
            case 0:
                ability = 3;
                break;
            case 1:
                ability = 5;
                break;
            case 2:
                ability = 0x41;
                break;
            case 3:
                ability = 0x42;
                break;
            case 5:
                ability = 0x93;
                break;
            case 6:
                ability = 0x15;
                break;
            default:
                return value;
            }
            const auto resistance = runtime.get_user_ability_value(ability, -1, &player, 0, nullptr);
            return ((100 - resistance) * value) / 100;
        }

        std::int32_t applyMagicResistanceToAreaDamage(std::int32_t value, PlayerRecord &player,
                                                      MonsterAreaCastRuntime &runtime)
        {
            std::int32_t reduction = 0;
            const bool protectedResistance = runtime.userHasAbility(0x33, -1, &player);
            if (!protectedResistance)
            {
                if (player.magicResistanceCopy > 50)
                {
                    reduction = (player.magicResistanceCopy - 50) / 2;
                }
                reduction = std::min<std::int32_t>(reduction, 50);
            }
            else
            {
                reduction = player.magicResistanceCopy / 2;
                reduction = std::min<std::int32_t>(reduction, 75);
            }
            if (reduction != 0)
            {
                return value - value * reduction / 100;
            }
            if (runtime.userHasAbility(0x33, -1, &player))
            {
                return value;
            }
            return value + value * (50 - player.magicResistanceCopy) / 100;
        }

    } // namespace

    // 00426398. Area spells use player +0x7c8 bit 0x10 as the selection mark.
    // The target-count and duration helpers are reconstructed separately; this
    // body retains the DLL's per-effect loops, one-effect display gate, and cache
    // reacquisition points.
    int monster_cast_area(MonsterRecord *caster, const KnownMonsterRecord *known, int attackProfile,
                          std::uint32_t explicitSpellId, std::int32_t castLevel, MonsterAreaCastRuntime &runtime)
    {
        const auto castRoll = runtime.genrdn(0, 100);
        if (!caster || !known)
        {
            return 0;
        }
        if (!runtime.get_room_data(caster->roomNumber, caster->mapNumber))
        {
            return 0;
        }

        auto *spell = attackProfile == -1 ? runtime.get_spell_data(explicitSpellId)
                                          : runtime.get_spell_data(known->attackAccuracyOrSpellAt12E[attackProfile]);
        const auto castChance =
            attackProfile == -1 ? 100 : static_cast<std::int32_t>(known->attackMinimumDamageAt13E[attackProfile]);
        const auto energyCost =
            attackProfile == -1 ? 0 : static_cast<std::int32_t>(known->attackEnergyAt190[attackProfile]);
        if (!spell)
        {
            return 0;
        }

        if (energyCost > static_cast<std::int32_t>(caster->energyAt16))
        {
            runtime.updateSelectedRoomUserStats();
            return 1;
        }

        int playerTargets = 0;
        int monsterTargets = 0;
        const auto targetCount = runtime.countValidMonsterTargets(*spell, *caster, playerTargets, monsterTargets);
        if (targetCount == 0)
        {
            return 0;
        }

        // Native reloads argument four even for profile casts. Current callers
        // pass the selected attack spell in that argument.
        spell = runtime.get_spell_data(explicitSpellId);
        const bool castSucceeded = castRoll < castChance;
        if (!castSucceeded)
        {
            spendFailedCastEnergy(*caster, energyCost);
            caster->dirty = 1;
            runtime.updateSelectedRoomUserStats();
            return 1;
        }

        caster->dirty = 1;
        caster->energyAt16 = subtractUnsignedWord(caster->energyAt16, energyCost);
        const auto maximumIncrease = spell->levelsPerMaximumIncreaseAtF3 == 0
                                         ? 0
                                         : castLevel * spell->maximumIncreaseAtF2 / spell->levelsPerMaximumIncreaseAtF3;
        const auto minimumIncrease = spell->levelsPerMinimumIncreaseAtF7 == 0
                                         ? 0
                                         : castLevel * spell->minimumIncreaseAtF6 / spell->levelsPerMinimumIncreaseAtF7;
        const auto maximum = static_cast<std::int32_t>(spell->maximumValueAtC2) + maximumIncrease;
        const auto minimum = std::min(static_cast<std::int32_t>(spell->minimumValueAtC0) + minimumIncrease, maximum);
        const auto baseValue = runtime.genrdn(0, maximum - minimum + 1) + minimum;
        auto roomValue = baseValue;
        switch (spell->targetTypeAtCC)
        {
        case 11:
        case 12:
        case 13:
            break;
        default:
            roomValue = baseValue / targetCount;
            break;
        }
        auto rounds = static_cast<std::int32_t>(spell->durationAtCE);
        if (spell->levelsPerDurationIncreaseAtF9 != 0 && attackProfile != -1)
        {
            const auto profileLevel = static_cast<std::int32_t>(known->attackMaximumDamageAt148[attackProfile]);
            rounds += (profileLevel / spell->levelsPerDurationIncreaseAtF9) * spell->durationIncreaseAtF8;
        }

        bool effectApplied = false;
        bool anyPlayerKilled = false;
        const auto forEachSelectedPlayer = [&](auto &&action)
        {
            for (int user = 0; user < runtime.terminalCount(); ++user)
            {
                if (!is_active_game_user(user, runtime))
                {
                    continue;
                }
                auto *player = runtime.get_player(user);
                if (!player || (player->flagsAt7C8 & 0x0010u) == 0 || player->roomNumber != caster->roomNumber ||
                    player->mapNumber != caster->mapNumber)
                {
                    continue;
                }
                action(user, *player);
            }
        };

        // Abilities 122 and 153 remove a specifically numbered active spell
        // before ordinary effects. The display flag is reset after each pre-pass.
        for (std::size_t abilitySlot = 0; abilitySlot < 10; ++abilitySlot)
        {
            const auto ability = spell->abilityIds[abilitySlot];
            const auto removedSpell = static_cast<std::int32_t>(spell->abilityValues[abilitySlot]);
            if ((ability != 122 && ability != 153) || removedSpell == 0 || !isPlayerAreaTarget(spell->targetTypeAtCC))
            {
                continue;
            }
            const auto castingSpell = spell->number;
            forEachSelectedPlayer(
                [&](int user, PlayerRecord &player)
                {
                    for (std::size_t activeSlot = 0; activeSlot < 10; ++activeSlot)
                    {
                        if (static_cast<std::int32_t>(player.activeSpells[activeSlot]) != removedSpell)
                        {
                            continue;
                        }
                        const auto *active = runtime.get_spell_data(player.activeSpells[activeSlot]);
                        if (!active)
                        {
                            player.activeSpells[activeSlot] = 0;
                            player.activeSpellValues[activeSlot] = 0;
                            player.activeSpellRounds[activeSlot] = 0;
                            continue;
                        }
                        spell = runtime.get_spell_data(castingSpell);
                        if (!effectApplied)
                        {
                            runtime.monsterDisplaySpellSuccess(user, *spell, *caster, player.name, baseValue);
                        }
                        effectApplied = true;
                        active = runtime.get_spell_data(player.activeSpells[activeSlot]);
                        const auto activeValue = player.activeSpellValues[activeSlot];
                        player.activeSpells[activeSlot] = 0;
                        player.activeSpellValues[activeSlot] = 0;
                        player.activeSpellRounds[activeSlot] = 0;
                        runtime.terminatePlayerSpell(user, player, *active, activeValue,
                                                     spell->abilityIds[abilitySlot] == 122);
                        runtime.calculateSecondaryStats(user, 2);
                        player.flagsAt7C8 &= static_cast<std::uint16_t>(~0x0010u);
                    }
                    spell = runtime.get_spell_data(castingSpell);
                });
            effectApplied = false;
        }

        const auto addMonsterDuration = [&](std::int32_t value)
        {
            add_monster_active_spell(caster, &spell->number, static_cast<std::int16_t>(rounds),
                                     static_cast<std::int16_t>(value));
        };
        const auto addRoomDuration = [&]()
        {
            if (!effectApplied && !runtime.addMonsterDurationSpellToRoom(*spell, roomValue, *caster))
            {
                return false;
            }
            effectApplied = true;
            return true;
        };
        const auto damageSelectedPlayer = [&](int user, PlayerRecord &player, std::int32_t damage)
        {
            player.healthAtB0 = subtractSignedWord(player.healthAtB0, damage);
            if (!effectApplied)
            {
                runtime.monsterDisplaySpellSuccess(user, *spell, *caster, player.name, damage);
            }
            if (runtime.checkKillUser(player, user) != 0)
            {
                runtime.distributeExperience(-1, 0, user, 0xffff, caster->roomNumber, caster->mapNumber);
                anyPlayerKilled = true;
            }
            else if (player.healthAtB0 < 1 && static_cast<std::int32_t>(player.healthAtB0) + damage > 0)
            {
                runtime.knockPlayerDown(player);
            }
        };

        for (std::size_t abilitySlot = 0; abilitySlot < 10; ++abilitySlot)
        {
            auto value = baseValue;
            if (spell->abilityValues[abilitySlot] != 0)
            {
                value = spell->abilityValues[abilitySlot];
            }
            const auto ability = spell->abilityIds[abilitySlot];
            const auto targetType = spell->targetTypeAtCC;

            if (isIgnoredAreaAbility(ability))
            {
                continue;
            }
            switch (ability)
            {
            case 1:
                if (isMonsterSelfAreaTarget(targetType))
                {
                    if (rounds != 0)
                    {
                        addMonsterDuration(value);
                    }
                }
                else if (isPlayerAreaTarget(targetType))
                {
                    if (spell->durationAtCE == 0)
                    {
                        if (isAreaDamageTarget(targetType))
                        {
                            forEachSelectedPlayer(
                                [&](int user, PlayerRecord &player) {
                                    damageSelectedPlayer(user, player,
                                                         scaleAreaPlayerValue(*spell, player, roomValue, runtime));
                                });
                        }
                        effectApplied = true;
                    }
                    else if (!addRoomDuration())
                    {
                        return 0;
                    }
                }
                break;

            case 8:
                if (isPlayerAreaTarget(targetType) && spell->durationAtCE == 0)
                {
                    forEachSelectedPlayer(
                        [&](int user, PlayerRecord &player)
                        {
                            const auto damage = scaleAreaPlayerValue(*spell, player, roomValue, runtime);
                            player.healthAtB0 = subtractSignedWord(player.healthAtB0, damage);
                            caster->currentHealthAt18 = addSignedWord(caster->currentHealthAt18, damage);
                            if (caster->currentHealthAt18 > caster->maximumHealthAt104)
                            {
                                caster->currentHealthAt18 = caster->maximumHealthAt104;
                            }
                            if (!effectApplied)
                            {
                                runtime.monsterDisplaySpellSuccess(user, *spell, *caster, player.name, damage);
                            }
                            if (runtime.checkKillUser(player, user) != 0)
                            {
                                runtime.distributeExperience(-1, 0, user, 0xffff, caster->roomNumber,
                                                             caster->mapNumber);
                                anyPlayerKilled = true;
                            }
                            else if (player.healthAtB0 < 1 && static_cast<std::int32_t>(player.healthAtB0) + damage > 0)
                            {
                                runtime.knockPlayerDown(player);
                            }
                        });
                    effectApplied = true;
                }
                break;

            case 11:
                if (isPlayerAreaTarget(targetType))
                {
                    if (spell->durationAtCE == 0)
                    {
                        forEachSelectedPlayer(
                            [&](int user, PlayerRecord &player)
                            {
                                const auto addition = scaleAreaPlayerValue(*spell, player, roomValue, runtime);
                                player.energyAtBA = addUnsignedWord(player.energyAtBA, addition);
                                if (!effectApplied)
                                {
                                    runtime.monsterDisplaySpellSuccess(user, *spell, *caster, player.name, addition);
                                }
                            });
                        effectApplied = true;
                    }
                    else if (!addRoomDuration())
                    {
                        return 0;
                    }
                }
                break;

            case 12:
                if ((targetType == 1 || targetType == 2 || targetType == 6) && spell->durationAtCE == 0)
                {
                    if (!effectApplied)
                    {
                        runtime.monsterDisplaySpellSuccess(-1, *spell, *caster, "everyone", value);
                    }
                    runtime.generateMonster(caster->roomNumber, caster->mapNumber, -1, value, 0, 65000, -1, 0, true);
                }
                break;

            case 17:
                if (isMonsterSelfAreaTarget(targetType))
                {
                    if (rounds != 0)
                    {
                        addMonsterDuration(value);
                    }
                }
                else if (isPlayerAreaTarget(targetType))
                {
                    forEachSelectedPlayer(
                        [&](int user, PlayerRecord &player)
                        {
                            const auto scaled = scaleAreaPlayerValue(*spell, player, roomValue, runtime);
                            damageSelectedPlayer(user, player,
                                                 applyMagicResistanceToAreaDamage(scaled, player, runtime));
                        });
                    effectApplied = true;
                }
                break;

            case 18:
                if (isMonsterSelfAreaTarget(targetType))
                {
                    if (rounds == 0)
                    {
                        const auto actual =
                            caster->maximumHealthAt104 < static_cast<std::int32_t>(caster->currentHealthAt18) + value
                                ? caster->maximumHealthAt104 - caster->currentHealthAt18
                                : value;
                        caster->currentHealthAt18 = addSignedWord(caster->currentHealthAt18, actual);
                        if (!effectApplied)
                        {
                            runtime.monsterDisplaySpellSuccess(-1, *spell, *caster, caster->name, actual);
                        }
                        effectApplied = true;
                    }
                    else
                    {
                        addMonsterDuration(value);
                    }
                }
                else if (isPlayerAreaTarget(targetType))
                {
                    if (spell->durationAtCE == 0)
                    {
                        forEachSelectedPlayer(
                            [&](int user, PlayerRecord &player)
                            {
                                const auto maximumHealth = signedWord(player.maximumHitPoints);
                                const auto actual =
                                    maximumHealth < static_cast<std::int32_t>(player.healthAtB0) + roomValue
                                        ? maximumHealth - player.healthAtB0
                                        : roomValue;
                                player.healthAtB0 = addSignedWord(player.healthAtB0, actual);
                                if (!effectApplied)
                                {
                                    runtime.monsterDisplaySpellSuccess(user, *spell, *caster, player.name, actual);
                                }
                            });
                        effectApplied = true;
                    }
                    else if (!addRoomDuration())
                    {
                        return 0;
                    }
                }
                break;

            case 19:
                if (isMonsterSelfAreaTarget(targetType))
                {
                    if (rounds != 0)
                    {
                        addMonsterDuration(value);
                    }
                }
                else if (isPlayerAreaTarget(targetType))
                {
                    if (spell->durationAtCE == 0)
                    {
                        forEachSelectedPlayer(
                            [&](int user, PlayerRecord &player)
                            {
                                if (runtime.userHasAbility(0x15, -1, &player))
                                {
                                    return;
                                }
                                if (player.spellStateAtBE < roomValue)
                                {
                                    player.spellStateAtBE = static_cast<std::int16_t>(roomValue);
                                }
                                if (!effectApplied)
                                {
                                    runtime.monsterDisplaySpellSuccess(user, *spell, *caster, player.name, roomValue);
                                }
                            });
                        effectApplied = true;
                    }
                    else
                    {
                        forEachSelectedPlayer(
                            [&](int, PlayerRecord &player)
                            {
                                if (!runtime.userHasAbility(0x15, -1, &player) && player.spellStateAtBE < roomValue)
                                {
                                    player.spellStateAtBE = static_cast<std::int16_t>(roomValue);
                                }
                            });
                        if (!addRoomDuration())
                        {
                            return 0;
                        }
                    }
                }
                break;

            case 20:
                if (targetType == 1 || targetType == 2 || targetType == 6)
                {
                    caster->slowDrainAt14 = subtractSignedWord(caster->slowDrainAt14, value);
                    if (caster->slowDrainAt14 < 0)
                    {
                        caster->slowDrainAt14 = 0;
                    }
                    if (!effectApplied)
                    {
                        runtime.monsterDisplaySpellSuccess(-1, *spell, *caster, caster->name, roomValue);
                    }
                    effectApplied = true;
                }
                else if (isPlayerAreaTarget(targetType))
                {
                    if (spell->durationAtCE == 0)
                    {
                        forEachSelectedPlayer(
                            [&](int user, PlayerRecord &player)
                            {
                                if (runtime.userHasAbility(0x15, -1, &player))
                                {
                                    return;
                                }
                                player.spellStateAtBE = subtractSignedWord(player.spellStateAtBE, roomValue);
                                if (!effectApplied)
                                {
                                    runtime.monsterDisplaySpellSuccess(user, *spell, *caster, player.name, roomValue);
                                }
                            });
                        effectApplied = true;
                    }
                    else if (!addRoomDuration())
                    {
                        return 0;
                    }
                }
                break;

            case 143:
                runtime.removeItemFromRoom(caster->roomNumber, caster->mapNumber, static_cast<std::uint32_t>(value));
                break;

            case 150:
                if (isPlayerAreaTarget(targetType))
                {
                    if (spell->durationAtCE == 0)
                    {
                        forEachSelectedPlayer(
                            [&](int user, PlayerRecord &player)
                            {
                                std::int32_t actual = roomValue;
                                if (roomValue < 1)
                                {
                                    if (static_cast<std::int32_t>(player.currentMana) + roomValue < 0)
                                    {
                                        actual = -player.currentMana;
                                    }
                                }
                                else if (player.maximumMana < static_cast<std::int32_t>(player.currentMana) + roomValue)
                                {
                                    actual = static_cast<std::int32_t>(player.maximumMana) - player.currentMana;
                                }
                                player.currentMana = addSignedWord(player.currentMana, actual);
                                if (!effectApplied)
                                {
                                    runtime.monsterDisplaySpellSuccess(user, *spell, *caster, player.name, actual);
                                }
                            });
                        effectApplied = true;
                    }
                    else if (!addRoomDuration())
                    {
                        return 0;
                    }
                }
                break;

            default:
                if (isMonsterSelfAreaTarget(targetType))
                {
                    if (rounds != 0)
                    {
                        addMonsterDuration(value);
                    }
                }
                else if (isPlayerAreaTarget(targetType) && spell->durationAtCE != 0 && !addRoomDuration())
                {
                    return 0;
                }
                break;
            }
        }

        runtime.updateSelectedRoomUserStats();
        return anyPlayerKilled ? 2 : 1;
    }

    // 00429a7c. The random upper argument is one past the inclusive value span,
    // matching the DLL's genrdn convention and preserving its call sequence.
    void cast_monster_spell_on_self(MonsterRecord &caster, const SpellRecord &spell, std::uint8_t castLevel,
                                    MonsterCastingRuntime &runtime, MonsterSelfCastCallbacks *callbacks)
    {
        const auto maximumIncrease =
            spell.levelsPerMaximumIncreaseAtF3 == 0
                ? 0
                : static_cast<std::int32_t>(castLevel) * spell.maximumIncreaseAtF2 / spell.levelsPerMaximumIncreaseAtF3;
        const auto minimumIncrease =
            spell.levelsPerMinimumIncreaseAtF7 == 0
                ? 0
                : static_cast<std::int32_t>(castLevel) * spell.minimumIncreaseAtF6 / spell.levelsPerMinimumIncreaseAtF7;

        const auto maximum = static_cast<std::int32_t>(spell.maximumValueAtC2) + maximumIncrease;
        const auto minimum = std::min(static_cast<std::int32_t>(spell.minimumValueAtC0) + minimumIncrease, maximum);
        const auto value = runtime.genrdn(0, maximum - minimum + 1) + minimum;
        runtime.displayMonsterSpellSuccess(-1, spell, caster, "itself", value);

        if (spell.durationAtCE != 0)
        {
            if (callbacks)
            {
                callbacks->beforeDurationInsert(caster, spell, spell.durationAtCE, value);
            }
            add_monster_active_spell(&caster, &spell.number, spell.durationAtCE, static_cast<std::int16_t>(value));
            for (std::size_t slot = 0; slot < 10; ++slot)
            {
                const auto abilityValue =
                    spell.abilityValues[slot] == 0 ? static_cast<std::int16_t>(value) : spell.abilityValues[slot];
                if (spell.abilityIds[slot] != 19)
                {
                    continue;
                }
                caster.dirty = 1;
                caster.slowDrainAt14 = static_cast<std::int16_t>(static_cast<std::uint16_t>(caster.slowDrainAt14) +
                                                                 static_cast<std::uint16_t>(abilityValue));
            }
            return;
        }

        for (std::size_t slot = 0; slot < 10; ++slot)
        {
            const auto abilityValue =
                spell.abilityValues[slot] == 0 ? value : static_cast<std::int32_t>(spell.abilityValues[slot]);
            if (spell.abilityIds[slot] != 12)
            {
                continue;
            }
            runtime.generateMonster(caster.roomNumber, caster.mapNumber, -1, abilityValue, 0, 65000, -1, 0, true);
        }
    }

    // 00429bca. Target type controls which of the three native casting paths is
    // entered. Types outside zero through thirteen do nothing.
    void dispatch_monster_spell(std::uint32_t spellId, std::uint8_t castLevel, const KnownMonsterRecord &known,
                                MonsterRecord &caster, int targetUser, const void *target, SpellRecords &spells,
                                MonsterCastingRuntime &runtime, MonsterSpellDispatchCallbacks *callbacks)
    {
        const auto id = static_cast<std::uint16_t>(spellId);
        const auto *spell = spells.get_spell_data(id);
        if (!spell)
        {
            return;
        }

        switch (spell->targetTypeAtCC)
        {
        case 0:
        case 8:
            if (target)
            {
                runtime.monsterCast(caster, known, -1, targetUser, target, id);
            }
            return;
        case 1:
        case 2:
        case 4:
            if (callbacks)
            {
                callbacks->castSelf(caster, *spell, castLevel);
            }
            else
            {
                cast_monster_spell_on_self(caster, *spell, castLevel, runtime);
            }
            return;
        case 3:
        case 5:
        case 6:
        case 7:
        case 9:
        case 10:
        case 11:
        case 12:
        case 13:
            runtime.monsterCastArea(caster, known, -1, id, castLevel);
            return;
        default:
            return;
        }
    }

    // 00429c70. Each chance byte is an absolute threshold for the same roll; the
    // first threshold greater than the roll wins.
    void select_random_monster_spell(const KnownMonsterRecord *known, MonsterRecord *caster, int targetUser,
                                     const void *target, SpellRecords &spells, MonsterCastingRuntime &runtime,
                                     MonsterSpellDispatchCallbacks *callbacks)
    {
        if (!known || !caster || !target || known->spellIdsAt1C0[0] == 0)
        {
            return;
        }
        const auto roll = runtime.genrdn(0, 100);
        for (std::size_t slot = 0; slot < 5; ++slot)
        {
            if (roll >= known->spellThresholdsAt1CA[slot])
            {
                continue;
            }
            dispatch_monster_spell(known->spellIdsAt1C0[slot], known->spellLevelsAt1CF[slot], *known, *caster,
                                   targetUser, target, spells, runtime, callbacks);
            return;
        }
    }

} // namespace wccmmud
