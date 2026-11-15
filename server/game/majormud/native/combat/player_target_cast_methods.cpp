#include "player_target_cast_methods.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view erasePrompt = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view red = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr std::string_view resourceRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                 "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr std::string_view failureCyan = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                 "\x1b[[\x1b[0;36m| \b \b \b \b]";
        constexpr std::string_view combatYellow = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                  "\x1b[[\x1b[0;33m| \b \b \b \b]";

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

        std::int32_t productPercent(std::int32_t a, std::int32_t b)
        {
            // IMUL followed by CDQ discards the high product before signed IDIV.
            return signed32(static_cast<std::uint32_t>(a) * static_cast<std::uint32_t>(b)) / 100;
        }

        bool playerTarget(const SpellRecord &spell)
        {
            return spell.targetTypeAtCC == 0 || spell.targetTypeAtCC == 2 || spell.targetTypeAtCC == 6 ||
                   spell.targetTypeAtCC == 8;
        }

        bool hostile(const SpellRecord &spell)
        {
            return spell.typeAtC4 < 3;
        }

        bool arenaExempt(const RoomRecord &room, const PlayerTargetCastSettings &settings)
        {
            return room.roomType == 5 && settings.arenaCombatExemption;
        }

        bool hasAbility(std::uint32_t ability, int user, const PlayerRecord &player, PlayerTargetCastRuntime &runtime)
        {
            return user_has_ability(ability, user, &player, runtime, runtime, runtime, runtime, runtime);
        }

        void spendEnergy(PlayerRecord &player, std::uint16_t cost)
        {
            player.energyAtBA = static_cast<std::uint16_t>(player.energyAtBA - cost);
        }

        void spendMana(PlayerRecord &player, std::int32_t cost)
        {
            player.currentMana = sub16(player.currentMana, cost);
        }

        void clearActiveSpell(PlayerRecord &player, int slot)
        {
            player.activeSpells[slot] = 0;
            player.activeSpellValues[slot] = 0;
            player.activeSpellRounds[slot] = 0;
        }

        struct PlayerCastEffects
        {
                int user;
                int targetUser;
                const SpellRecord &spell;
                PlayerRecord &caster;
                PlayerRecord &target;
                RoomRecord &room;
                PlayerTargetCastState &globals;
                const PlayerTargetCastSettings &settings;
                PlayerTargetCastRuntime &runtime;
                bool displayed = false;
                bool targetDied = false;
                std::int32_t chainedSpell = 0;
                std::int32_t chainChance = 100;
                std::int32_t value = 0;

                void display(std::int32_t amount)
                {
                    if (!displayed)
                    {
                        runtime.displaySpellSuccess(user, targetUser, spell, &caster, target.name, amount);
                    }
                    displayed = true;
                }

                void duration(std::int32_t amount)
                {
                    if (!displayed)
                    {
                        add_cast_spell_to_user(targetUser, spell.number, spell.durationAtCE, amount, &spell, user,
                                               &caster, true, runtime, runtime);
                    }
                    displayed = true; // native retains this even when insertion fails
                }

                void deathOrKnockdown(std::int32_t damage)
                {
                    if (runtime.checkKillUser(target, targetUser))
                    {
                        targetDied = true;
                        runtime.distributeExperience(user, 0, targetUser, 0xffff, caster.roomNumber, caster.mapNumber);
                    }
                    else if (target.healthAtB0 < 1 && add32(target.healthAtB0, damage) > 0)
                    {
                        runtime.knockPlayerDown(-1, target);
                    }
                }

                bool applyStatDuration()
                {
                    const auto kind = spell.targetTypeAtCC;
                    if (kind == 0 || kind == 1 || kind == 2 || kind == 6 || kind == 8)
                    {
                        if (spell.durationAtCE == 0)
                        {
                            runtime.sillySpell(user, spell, 1);
                            return false;
                        }
                        if (!displayed && add_cast_spell_to_user(targetUser, spell.number, spell.durationAtCE, value,
                                                                 &spell, user, &caster, false, runtime, runtime) < 0)
                        {
                            return false;
                        }
                        displayed = true;
                        return true;
                    }
                    if (kind == 3 || kind == 5 || (kind >= 9 && kind <= 13))
                    {
                        runtime.sillySpell(user, spell, 1);
                    }
                    return false;
                }

                bool dispelExactSpells(std::int32_t rolledValue)
                {
                    bool terminated = false;
                    for (int slot = 0; slot < 10; ++slot)
                    {
                        if (spell.abilityIds[slot] != 122 && spell.abilityIds[slot] != 153)
                        {
                            continue;
                        }
                        value = spell.abilityValues[slot] == 0 ? rolledValue : spell.abilityValues[slot];
                        if (!playerTarget(spell))
                        {
                            continue;
                        }
                        for (int active = 0; active < 10; ++active)
                        {
                            if (target.activeSpells[active] == 0 ||
                                static_cast<std::int32_t>(target.activeSpells[active]) != value)
                            {
                                continue;
                            }
                            const auto *oldSpell = runtime.get_spell_data(target.activeSpells[active]);
                            if (!oldSpell)
                            {
                                clearActiveSpell(target, active);
                                continue;
                            }
                            display(value);
                            // The original reloads after the display call. Keep the
                            // shared-cache alias and its second lookup, including null.
                            oldSpell = runtime.get_spell_data(target.activeSpells[active]);
                            const auto oldValue = target.activeSpellValues[active];
                            clearActiveSpell(target, active);
                            runtime.terminatePlayerSpell(targetUser, target, oldSpell, oldValue,
                                                         spell.abilityIds[slot] == 122);
                            terminated = true;
                            break;
                        }
                    }
                    return terminated;
                }

                void dispelByAbility(bool diseaseOnly)
                {
                    display(value);
                    for (int active = 0; active < 10; ++active)
                    {
                        if (target.activeSpells[active] == 0)
                        {
                            continue;
                        }
                        const auto *oldSpell = runtime.get_spell_data(target.activeSpells[active]);
                        if (!oldSpell)
                        {
                            clearActiveSpell(target, active);
                            continue;
                        }
                        if (!diseaseOnly)
                        {
                            if (value != -1 &&
                                !spell_has_ability(static_cast<std::uint32_t>(value), 0, oldSpell, runtime))
                            {
                                continue;
                            }
                            const auto oldValue = target.activeSpellValues[active];
                            clearActiveSpell(target, active);
                            runtime.terminatePlayerSpell(targetUser, target, oldSpell, oldValue, true);
                        }
                        else
                        {
                            for (int slot = 0; slot < 10; ++slot)
                            {
                                if (oldSpell->abilityIds[slot] != 74 && oldSpell->abilityIds[slot] != 75)
                                {
                                    continue;
                                }
                                const auto oldValue = target.activeSpellValues[active];
                                clearActiveSpell(target, active);
                                runtime.terminatePlayerSpell(targetUser, target, oldSpell, oldValue, true);
                                break;
                            }
                        }
                    }
                }

                void apply(std::uint16_t ability, std::int32_t rolledValue)
                {
                    switch (ability)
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
                        return;
                    case 1:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        if (spell.durationAtCE != 0)
                        {
                            duration(value);
                            return;
                        }
                        {
                            // Inline 0043fef4's low-32-bit product; the older shared
                            // draft widens this product (REC-006 / MTC-07).
                            const auto percent = runtime.get_user_ability_value(165, -1, &caster, 0, nullptr);
                            const auto damage = productPercent(add32(percent, 100), value);
                            target.healthAtB0 = sub16(target.healthAtB0, damage);
                            display(damage);
                            deathOrKnockdown(damage);
                        }
                        return;
                    case 6:
                        runtime.sillySpell(user, spell, 1);
                        return;
                    case 8:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        if (spell.durationAtCE != 0)
                        {
                            runtime.sillySpell(user, spell, 1);
                            return;
                        }
                        target.healthAtB0 = sub16(target.healthAtB0, value);
                        caster.healthAtB0 = add16(caster.healthAtB0, value);
                        if (caster.healthAtB0 > signed16(caster.maximumHitPoints))
                        {
                            caster.healthAtB0 = signed16(caster.maximumHitPoints);
                        }
                        display(value);
                        deathOrKnockdown(value);
                        return;
                    case 11:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        if (spell.durationAtCE != 0)
                        {
                            duration(value);
                            return;
                        }
                        target.energyAtBA =
                            static_cast<std::uint16_t>(target.energyAtBA + static_cast<std::uint16_t>(value));
                        display(value);
                        return;
                    case 12:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        if (spell.durationAtCE != 0)
                        {
                            runtime.sillySpell(user, spell, 1);
                            return;
                        }
                        if (!displayed)
                        {
                            runtime.displaySpellSuccess(user, targetUser, spell, &caster, target.name, value);
                        }
                        // Native intentionally leaves the shared display flag clear.
                        {
                            const auto number = runtime.generateMonster(caster.roomNumber, caster.mapNumber, -1, value,
                                                                        0, 65000, -1, 0, true);
                            if (number != 0)
                            {
                                auto *child = runtime.mutableMonsterData(number);
                                if (child)
                                {
                                    // TODO: native behavior: unbounded owner-name copy;
                                    // this branch does not explicitly mark the record dirty.
                                    std::strcpy(child->ownerName, target.name);
                                    child->attackBlockAt116 = 0;
                                }
                            }
                        }
                        return;
                    case 15:
                    case 16:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        if (spell.durationAtCE != 0)
                        {
                            duration(value);
                            return;
                        }
                        if (ability == 15)
                        {
                            target.spellCounterAtCE = add16(target.spellCounterAtCE, value);
                        }
                        else
                        {
                            target.spellCounterAtD0 = add16(target.spellCounterAtD0, value);
                        }
                        return; // no immediate success message in these two branches
                    case 17:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        {
                            const auto percent = runtime.get_user_ability_value(165, -1, &caster, 0, nullptr);
                            value = add32(value, productPercent(percent, value));
                            std::int32_t reduction = 0;
                            if (hasAbility(51, -1, target, runtime))
                            {
                                reduction = std::min<std::int32_t>(target.magicResistanceCopy / 2, 75);
                            }
                            else
                            {
                                if (target.magicResistanceCopy > 50)
                                {
                                    reduction = (target.magicResistanceCopy - 50) / 2;
                                }
                                if (reduction > 50)
                                {
                                    reduction = 50;
                                }
                            }
                            std::int32_t damage;
                            if (reduction == 0)
                            {
                                // Native repeats this lookup; do not reuse its first result.
                                if (hasAbility(51, -1, target, runtime))
                                {
                                    damage = value;
                                }
                                else
                                {
                                    damage = add32(value, productPercent(value, 50 - static_cast<std::int32_t>(
                                                                                         target.magicResistanceCopy)));
                                }
                            }
                            else
                            {
                                damage = sub32(value, productPercent(value, reduction));
                            }
                            target.healthAtB0 = sub16(target.healthAtB0, damage);
                            display(damage);
                            deathOrKnockdown(damage);
                        }
                        return;
                    case 18:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        if (spell.durationAtCE != 0)
                        {
                            duration(value);
                            return;
                        }
                        {
                            const auto maximum = static_cast<std::int32_t>(signed16(target.maximumHitPoints));
                            const auto actual =
                                add32(target.healthAtB0, value) > maximum ? sub32(maximum, target.healthAtB0) : value;
                            target.healthAtB0 = add16(target.healthAtB0, actual);
                            // Native displays the common rolled value, even with an override.
                            display(rolledValue);
                        }
                        return;
                    case 19:
                        if (!playerTarget(spell) || hasAbility(21, -1, target, runtime))
                        {
                            return;
                        }
                        if (target.spellStateAtBE < value)
                        {
                            target.spellStateAtBE = signed16(static_cast<std::uint16_t>(value));
                        }
                        if (spell.durationAtCE == 0)
                        {
                            display(value);
                        }
                        else
                        {
                            duration(value);
                        }
                        return;
                    case 20:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        if (spell.durationAtCE != 0)
                        {
                            duration(value);
                            return;
                        }
                        runtime.terminateFirstDurationSixSpell(targetUser, target);
                        target.spellStateAtBE = sub16(target.spellStateAtBE, value);
                        if (target.spellStateAtBE < 0)
                        {
                            target.spellStateAtBE = 0;
                        }
                        display(value);
                        return;
                    case 44:
                    case 45:
                    case 46:
                    case 47:
                    case 48:
                    case 49:
                        if (!applyStatDuration())
                        {
                            return;
                        }
                        {
                            auto add = [this](std::uint16_t &field)
                            { field = static_cast<std::uint16_t>(field + static_cast<std::uint16_t>(value)); };
                            switch (ability)
                            {
                            case 44:
                                add(target.effectiveIntellect);
                                break;
                            case 45:
                                add(target.effectiveWillpower);
                                break;
                            case 46:
                                add(target.effectiveStrength);
                                break;
                            case 47:
                                add(target.effectiveHealth);
                                break;
                            case 48:
                                add(target.effectiveAgility);
                                break;
                            case 49:
                                add(target.effectiveCharm);
                                break;
                            }
                            runtime.calculateSecondaryStats(targetUser, 2);
                        }
                        return;
                    case 73:
                    case 81:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        if (spell.durationAtCE == 0)
                        {
                            dispelByAbility(ability == 81);
                        }
                        else
                        {
                            runtime.sillySpell(user, spell, 1);
                        }
                        return;
                    case 84:
                        switch (spell.targetTypeAtCC)
                        {
                        case 1:
                        case 2:
                        case 6:
                            if (spell.durationAtCE != 0)
                            {
                                runtime.sillySpell(user, spell, 0);
                                return;
                            }
                            display(value);
                            for (int slot = 0; slot < 20; ++slot)
                            {
                                if (target.wornItems[slot] == 0)
                                {
                                    continue;
                                }
                                const auto *item = runtime.get_item_data(target.wornItems[slot]);
                                if (!item)
                                {
                                    continue;
                                }
                                const auto required = get_item_ability_value(83, 0, item, runtime);
                                if (item_has_ability(82, 0, item, runtime) || (required > 0 && required < caster.level))
                                {
                                    runtime.removeArmour(targetUser, item->name, true);
                                }
                            }
                            return;
                        case 3:
                        case 5:
                        case 9:
                        case 10:
                        case 11:
                        case 12:
                        case 13:
                            runtime.sillySpell(user, spell, 0);
                            return;
                        default:
                            return;
                        }
                    case 85:
                        if (target.weaponHand != 0)
                        {
                            const auto *item = runtime.get_item_data(target.weaponHand);
                            if (!item || get_item_ability_value(86, 0, item, runtime) >= value)
                            {
                                return;
                            }
                            runtime.unequipApplyItemAbilities(targetUser, target, *item);
                            target.weaponHand = 0;
                            if (arenaExempt(room, settings))
                            {
                                runtime.append(
                                    formatText("If this wasn't a combat arena then you would have shattered %s's %s\r",
                                               target.name, item->name));
                                runtime.tell_user(user);
                                runtime.append(formatText(
                                    "Your %s would have been shattered if this was not a combat arena!\r", item->name));
                                runtime.prfPrompt(targetUser);
                                runtime.tell_user(targetUser);
                            }
                            else
                            {
                                std::int32_t uses = 0;
                                if (runtime.removeInventoryItem(targetUser, item->number, uses, nullptr))
                                {
                                    runtime.append(formatText("You have shattered %s's %s\r", target.name, item->name));
                                    runtime.tell_user(user);
                                    runtime.append(formatText("Your %s has been shattered!\r", item->name));
                                    runtime.prfPrompt(targetUser);
                                    runtime.tell_user(targetUser);
                                }
                            }
                            runtime.calculateSecondaryStats(targetUser, 2);
                        }
                        return;
                    case 88:
                        if (!applyStatDuration())
                        {
                            return;
                        }
                        target.maximumHitPoints =
                            static_cast<std::uint16_t>(target.maximumHitPoints + static_cast<std::uint16_t>(value));
                        target.healthAtB0 = add16(target.healthAtB0, value);
                        runtime.calculateSecondaryStats(targetUser, 2);
                        return;
                    case 95:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        if (spell.durationAtCE != 0)
                        {
                            runtime.sillySpell(user, spell, 1);
                            return;
                        }
                        value = target.healthAtB0 < 0
                                    ? sub32(0, settings.deathHealthThreshold)
                                    : add32(sub32(target.healthAtB0, settings.deathHealthThreshold), 1);
                        target.healthAtB0 = sub16(target.healthAtB0, value);
                        display(value);
                        deathOrKnockdown(value);
                        return;
                    case 140:
                        globals.destinationRoom = static_cast<std::uint32_t>(value);
                        return;
                    case 141:
                        globals.destinationMap = static_cast<std::uint32_t>(value);
                        return;
                    case 143:
                        runtime.removeRoomItem(caster.roomNumber, caster.mapNumber, static_cast<std::uint32_t>(value));
                        return;
                    case 148:
                        runtime.performTextBlockAsSpecialCommand(targetUser, value);
                        display(value);
                        return;
                    case 150:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        if (spell.durationAtCE != 0)
                        {
                            duration(value);
                            return;
                        }
                        {
                            const auto actual = add32(target.currentMana, value) > target.maximumMana
                                                    ? sub32(target.maximumMana, target.currentMana)
                                                    : value;
                            target.currentMana = add16(target.currentMana, actual);
                            if (target.currentMana < 0)
                            {
                                target.currentMana = 0;
                            }
                            display(actual);
                        }
                        return;
                    case 151:
                        if (spell.durationAtCE == 0)
                        {
                            chainedSpell = value;
                        }
                        return;
                    case 160:
                        if (applyStatDuration())
                        {
                            add_spell_to_spellbook(targetUser, static_cast<std::uint32_t>(value), runtime);
                        }
                        return;
                    case 164:
                        chainChance = value;
                        return;
                    default:
                        if (!playerTarget(spell))
                        {
                            return;
                        }
                        if (spell.durationAtCE == 0)
                        {
                            runtime.sillySpell(user, spell, 1);
                        }
                        else
                        {
                            duration(value);
                        }
                        return;
                    }
                }
        };

        void reportFailedCast(int user, int targetUser, const SpellRecord &spell, const PlayerRecord &caster,
                              const PlayerRecord &target, bool resisted, PlayerTargetCastRuntime &runtime)
        {
            runtime.append(failureCyan);
            runtime.append(formatText(resisted ? "You attempt to cast %s at %s, but the spell is resisted.\r"
                                               : "You attempt to cast %s at %s, but fail.\r",
                                      spell.name, target.name));
            runtime.prfPrompt(user);
            runtime.tell_user(user);
            runtime.append(failureCyan);
            runtime.append(
                formatText(resisted ? "You resisted %s's %s.\r" : "%s attempted to cast %s on you, but failed.\r",
                           caster.name, spell.name));
            runtime.prfPrompt(targetUser);
            runtime.tell_user(targetUser);
            runtime.append(failureCyan);
            if (resisted)
            {
                runtime.append(formatText("%s resisted %s's %s.\r", target.name, caster.name, spell.name));
            }
            else
            {
                runtime.append(
                    formatText("%s attempted to cast %s at %s, but failed.\r", caster.name, spell.name, target.name));
            }
            runtime.tell_room(caster.mapNumber, caster.roomNumber, user, targetUser, 10, 1, 1, 0xff);
        }

    } // namespace

    std::uint8_t cast_user_target(const SpellRecord *spell, int user, int targetUser, std::uint8_t mode,
                                  std::uint8_t announceAttack, AutocombatState &autocombat,
                                  PlayerTargetCastState &globals, const PlayerTargetCastSettings &settings,
                                  PlayerTargetCastRuntime &runtime)
    {
        auto *caster = runtime.get_player(user);
        auto *target = runtime.get_player(targetUser);
        if (!spell || !caster || !target)
        {
            return 0;
        }

        const auto engage = [&] { engage_autocombat(user, targetUser, 0xffff, 1, spell->number, autocombat); };
        if (runtime.checkConfusion(user, *caster))
        {
            if (autocombat.processing)
            {
                caster->energyAtBA = 0;
                engage();
            }
            return 0;
        }
        if (caster->healthAtB0 < 1 || (caster->flagsAt7C8 & 0x80u) != 0)
        {
            if (autocombat.processing)
            {
                runtime.displayAutocombatBroken(user, false);
            }
            return 0;
        }
        clear_spell_told_flags(runtime.spellToldFlags());
        if (hasAbility(79, -1, *caster, runtime))
        {
            runtime.append(red);
            runtime.append("Your spell fails!\r");
            runtime.tell_user(user);
            return 0;
        }
        const auto *profession = runtime.get_class_data(caster->classId);
        if (!profession)
        {
            return 0;
        }
        if (profession->magicType == 5 && !mode && hasAbility(159, -1, *caster, runtime))
        {
            runtime.append(red);
            runtime.append("Your power fails!\r");
            runtime.tell_user(user);
            return 0;
        }
        auto *room = runtime.get_room_data(caster->roomNumber, caster->mapNumber);
        if (!room)
        {
            return 0;
        }
        globals.destinationRoom = 0;
        globals.destinationMap = 0;
        caster->flagsAt6F4 &= 0xfbfbu;
        if (spell->typeAtC4 != 3)
        {
            target->flagsAt6F4 &= 0xfbfbu;
        }
        caster->movementBlockAt5F6 = 0;

        if (hostile(*spell) && user == targetUser)
        {
            runtime.append(erasePrompt);
            runtime.append("Why would you want to attack yourself?\r");
            runtime.tell_user(user);
            return 0;
        }
        if (settings.combatRoomPolicy != 2 && (room->flagsAt564 & 1u) != 0 && runtime.diagnosticMode(user) == 0 &&
            (hostile(*spell) || spell_has_ability(52, 0, spell, runtime)))
        {
            if (!autocombat.processing)
            {
                runtime.append(erasePrompt);
                if (!runtime.displayProtectedReason(*caster))
                {
                    runtime.append("You are overcome with a feeling of guilt and break off your attack.\r");
                    runtime.tell_user(user);
                }
            }
            else
            {
                kill_autocombat(user, true, autocombat, runtime);
                runtime.displayAutocombatBroken(user, false);
            }
            return 0;
        }
        if (user == targetUser && spell->targetTypeAtCC != 6)
        {
            return runtime.castNoTarget(spell, user, mode);
        }

        const auto targetAllowed = [&]
        {
            if (!arenaExempt(*room, settings) &&
                !runtime.hostilePlayerTargetAllowed(*caster, *target, user, targetUser) &&
                runtime.diagnosticMode(user) == 0)
            {
                runtime.append("Such an attack would result in a very unbalanced combat round.\r");
                runtime.tell_user(user);
                return false;
            }
            return true;
        };
        const auto penalize = [&] { return runtime.addEvilPoints(user, targetUser, 10, 11, false); };
        bool castSucceeded = false;
        if (mode)
        {
            if (hostile(*spell) && !targetAllowed())
            {
                return 0;
            }
            if (spell->requiredMagicType != 0 && (profession->magicType != spell->requiredMagicType ||
                                                  profession->magicLevel < spell->requiredMagicLevel))
            {
                return 0;
            }
            castSucceeded = true;
            if (hostile(*spell) && !arenaExempt(*room, settings) && penalize())
            {
                return 0;
            }
        }
        if (!playerTarget(*spell))
        {
            runtime.append(resourceRed);
            runtime.append("You may not cast that spell on a user!\r");
            runtime.tell_user(user);
            return 0;
        }
        if (caster->roomNumber != target->roomNumber || caster->mapNumber != target->mapNumber)
        {
            if (autocombat.processing)
            {
                if ((caster->flagsAt6F4 & 0x0200u) != 0)
                {
                    caster->autocombatRoomChangeAt723 =
                        static_cast<std::uint8_t>(caster->autocombatRoomChangeAt723 + 1);
                    if (caster->autocombatRoomChangeAt723 > 1)
                    {
                        kill_autocombat(user, true, autocombat, runtime);
                        runtime.displayAutocombatBroken(user, false);
                        return 0;
                    }
                }
                engage();
            }
            return 0;
        }
        caster->flagsAt6F4 &= 0xfdffu;
        runtime.stopUsersExit(targetUser);
        if (caster->level < spell->requiredLevel)
        {
            runtime.append("This spell is too powerful for you to control.\r");
            runtime.tell_user(user);
            return 0;
        }

        bool bypassLevelResistance = false;
        bool alwaysResisted = false;
        for (int slot = 0; slot < 10; ++slot)
        {
            switch (spell->abilityIds[slot])
            {
            case 19:
                if (hasAbility(21, -1, *target, runtime))
                {
                    alwaysResisted = true;
                }
                break;
            case 52:
                if (!arenaExempt(*room, settings))
                {
                    // Unlike the normal hostile path, this check applies only to type 3.
                    if (spell->typeAtC4 == 3 && !targetAllowed())
                    {
                        return 0;
                    }
                    if (penalize())
                    {
                        return 0;
                    }
                }
                break;
            case 74:
            case 75:
                if (hasAbility(81, targetUser, *target, runtime))
                {
                    alwaysResisted = true;
                }
                break;
            case 144:
                bypassLevelResistance = true;
                break;
            case 163:
                if (!runtime.consumeSpellMaterialComponent(*caster, user, *spell,
                                                           static_cast<std::uint32_t>(spell->abilityValues[slot])))
                {
                    return 0;
                }
                break;
            default:
                break;
            }
        }
        if (!alwaysResisted && spell->durationAtCE != 0 && spell->typeAtC4 == 0 && spell->modifierTypeAtD0 == 6 &&
            hasAbility(21, -1, *target, runtime))
        {
            alwaysResisted = true;
        }

        const auto energyCost = [&] { return static_cast<std::uint16_t>(spell->energyAtBC); };
        const auto hasResources = [&]
        { return caster->energyAtBA >= energyCost() && caster->currentMana >= spell->manaAtF0; };
        bool stop = false;
        if (!hasResources() && autocombat.processing)
        {
            if (caster->energyAtBA >= energyCost())
            {
                spendEnergy(*caster, energyCost());
            }
            stop = true;
        }
        if (!autocombat.processing && !bypassLevelResistance)
        {
            const auto level = spell->requiredLevel;
            const auto resistance = runtime.get_user_ability_value(139, -1, target, 0, nullptr);
            if (level < resistance)
            {
                runtime.append(formatText("Your spell has no effect on %s.\r", target->name));
                runtime.tell_user(user);
                return 0;
            }
        }

        PlayerCastEffects effect{user, targetUser, *spell, *caster, *target, *room, globals, settings, runtime};
        std::uint8_t result = 1;
        int attempts = 0;
        std::int32_t modifier = 0; // native retains this across attempts
        while (!stop && !effect.targetDied && attempts < 20)
        {
            bool resisted = alwaysResisted;
            effect.displayed = false;
            ++attempts;
            if (mode)
            {
                stop = true;
            }
            else
            {
                castSucceeded = false;
            }
            if (profession->magicType == 5)
            {
                castSucceeded = true;
            }
            clear_spell_told_flags(runtime.spellToldFlags());
            const auto castingRoll = runtime.genrdn(0, 100);

            if (!mode)
            {
                if (hostile(*spell))
                {
                    if (!autocombat.processing && !targetAllowed())
                    {
                        return 0;
                    }
                    if (!autocombat.processing && spell->durationAtCE == 0)
                    {
                        if (!arenaExempt(*room, settings) && penalize())
                        {
                            return 0;
                        }
                        runtime.append(combatYellow);
                        runtime.append("*Combat Engaged*\r");
                        runtime.tell_user(user);
                        if (announceAttack)
                        {
                            if ((target->flagsAt700 & 2u) == 0)
                            {
                                runtime.append(combatYellow);
                                runtime.append(formatText("%s moves to attack you!\r", caster->name));
                                runtime.prfPrompt(targetUser);
                                runtime.tell_user(targetUser);
                            }
                            else
                            {
                                runtime.btuclo(targetUser);
                                runtime.btuinj(targetUser, 3);
                                runtime.append(combatYellow);
                                runtime.append(formatText("%s moves to attack you!\r", caster->name));
                                runtime.prfPrompt(targetUser);
                                runtime.transmitCurrentOutputBuffer(targetUser);
                                runtime.clrprf();
                                runtime.btucli(targetUser);
                            }
                            runtime.append(combatYellow);
                            runtime.append(formatText("%s moves to attack %s.\r", caster->name, target->name));
                            runtime.tell_room(caster->mapNumber, caster->roomNumber, user, targetUser, 0, 1, 1, 0xff);
                        }
                        caster->energyAtBA = 0;
                        engage();
                        return 1;
                    }
                }
                else
                {
                    stop = true;
                    if ((caster->flagsAt700 & 4u) == 0)
                    {
                        runtime.append(formatText("You have already %s this round!\r",
                                                  profession->magicType == 5 ? "invoked a power" : "cast a spell"));
                        runtime.tell_user(user);
                        return 0;
                    }
                    caster->flagsAt700 &= 0xfffbu;
                }
                if (spell->difficultyAtC8 >= 200)
                {
                    castSucceeded = true;
                }
                else if (std::min<std::int32_t>(signed16(caster->spellCasting) + spell->difficultyAtC8, 98) >
                         castingRoll)
                {
                    castSucceeded = true;
                }
            }
            if (castSucceeded)
            {
                modifier = get_spell_random_modifier(*spell, target, runtime);
            }

            if (!hasResources())
            {
                if (!autocombat.processing)
                {
                    runtime.append(resourceRed);
                    if (caster->energyAtBA < energyCost())
                    {
                        runtime.append(formatText("You have already %s this round!\r",
                                                  profession->magicType == 5 ? "invoked a power" : "cast a spell"));
                        runtime.tell_user(user); // native also flushes at the common tail
                    }
                    else if (caster->currentMana < spell->manaAtF0)
                    {
                        profession = runtime.get_class_data(caster->classId);
                        if (!profession)
                        {
                            return 0;
                        }
                        runtime.append(formatText("You do not have enough %s.\r", profession->magicType == 5
                                                                                      ? "kai to invoke that power"
                                                                                      : "mana to cast that spell"));
                    }
                    runtime.tell_user(user);
                }
                else
                {
                    if (caster->energyAtBA >= energyCost())
                    {
                        spendEnergy(*caster, energyCost());
                    }
                    stop = true;
                }
                if (attempts == 1)
                {
                    result = 0;
                }
            }
            else
            {
                if (worn_item_has_ability(target, spell->number, runtime))
                {
                    resisted = true;
                }
                else
                {
                    // This lookup precedes the cast-success gate in the DLL.
                    const auto resistanceKind = static_cast<std::uint8_t>(spell->resistanceTypeAtC6);
                    if ((resistanceKind == 2 || (hasAbility(51, -1, *target, runtime) &&
                                                 static_cast<std::uint8_t>(spell->resistanceTypeAtC6) == 1)) &&
                        castSucceeded)
                    {
                        const auto roll = runtime.genrdn(1, 100);
                        if (roll <= std::min<std::int32_t>(target->magicResistanceCopy / 2, 98))
                        {
                            resisted = true;
                        }
                    }
                }
                if (resisted || !castSucceeded)
                {
                    reportFailedCast(user, targetUser, *spell, *caster, *target, resisted, runtime);
                    spendEnergy(*caster, energyCost());
                    spendMana(*caster, std::max<std::int32_t>(spell->manaAtF0 / 2, 0));
                }
                else
                {
                    spendEnergy(*caster, energyCost());
                    spendMana(*caster, std::max<std::int32_t>(spell->manaAtF0, 0));
                    const auto level = spell->durationLevelCapAtA2 > 0 && caster->level > spell->durationLevelCapAtA2
                                           ? static_cast<std::int32_t>(spell->durationLevelCapAtA2)
                                           : static_cast<std::int32_t>(caster->level);
                    const auto maximumIncrease =
                        spell->levelsPerMaximumIncreaseAtF3 == 0
                            ? 0
                            : spell->maximumIncreaseAtF2 * level / spell->levelsPerMaximumIncreaseAtF3;
                    const auto minimumIncrease =
                        spell->levelsPerMinimumIncreaseAtF7 == 0
                            ? 0
                            : spell->minimumIncreaseAtF6 * level / spell->levelsPerMinimumIncreaseAtF7;
                    const auto maximum = spell->maximumValueAtC2 + maximumIncrease;
                    auto minimum = spell->minimumValueAtC0 + minimumIncrease;
                    if (minimum > maximum)
                    {
                        minimum = maximum;
                    }
                    const auto roll = runtime.genrdn(0, maximum - minimum + 1);
                    const auto rolledValue = productPercent(sub32(100, modifier), add32(roll, minimum));
                    effect.value = rolledValue;
                    if (runtime.diagnosticMode(user) == 1)
                    {
                        runtime.append(formatText("Min/Max %d/%d -- Spell Min/Max %d/%d  (%d)\r", minimum, maximum,
                                                  spell->minimumValueAtC0, spell->maximumValueAtC2, rolledValue));
                        runtime.tell_user(user);
                    }
                    // A successful exact dispel stops before ordinary effects,
                    // destination handling, and chained-spell dispatch.
                    if (effect.dispelExactSpells(rolledValue))
                    {
                        stop = true;
                        break;
                    }
                    for (int slot = 0; slot < 10 && !effect.targetDied; ++slot)
                    {
                        effect.value = spell->abilityValues[slot] == 0 ? rolledValue : spell->abilityValues[slot];
                        if (runtime.diagnosticMode(user) == 1 && spell->abilityIds[slot] < 191 &&
                            spell->abilityIds[slot] != 0)
                        {
                            runtime.append(erasePrompt);
                            const std::string abilityName(runtime.abilityName(spell->abilityIds[slot]));
                            runtime.append(formatText("%s (%d)\r", abilityName.c_str(), effect.value));
                            runtime.tell_user(user);
                        }
                        effect.apply(spell->abilityIds[slot], rolledValue);
                    }
                    if (!effect.targetDied && globals.destinationRoom != 0 && globals.destinationMap != 0 &&
                        runtime.destinationMapAvailable(globals.destinationMap))
                    {
                        // TODO: native behavior: this message uses caster as both
                        // user arguments even though it is moving the target.
                        if (!effect.displayed)
                        {
                            runtime.displaySpellSuccess(user, user, *spell, caster, target->name, effect.value);
                        }
                        target->draggedUser = -1;
                        runtime.stopFollowing(targetUser, -1);
                        runtime.setPlayerRoom(targetUser, globals.destinationRoom, globals.destinationMap, 0);
                    }
                }
            }
            if (!effect.targetDied && effect.chainedSpell != 0 && runtime.genrdn(0, 100) < effect.chainChance)
            {
                auto *chained = runtime.allocateSpell(static_cast<std::uint32_t>(effect.chainedSpell));
                cast_user_target(chained, user, targetUser, mode, announceAttack, autocombat, globals, settings,
                                 runtime);
                runtime.freeSpell(chained);
                effect.chainedSpell = 0;
                effect.chainChance = 100;
                stop = true;
            }
        }
        if (effect.targetDied)
        {
            return 2;
        }
        if (autocombat.processing)
        {
            if (caster->currentMana < spell->manaAtF0)
            {
                caster->energyAtBA = 0;
            }
            engage();
        }
        runtime.calculateSecondaryStats(targetUser, 2);
        return result;
    }

} // namespace wccmmud
