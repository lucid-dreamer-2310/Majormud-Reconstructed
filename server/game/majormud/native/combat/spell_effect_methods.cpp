#include "spell_effect_methods.hpp"
#include "equipment_methods.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {

        template <typename... Args> std::string formatSpellTemplate(std::string_view format, Args... args)
        {
            std::array<char, 512> buffer{};
            std::snprintf(buffer.data(), buffer.size(), std::string(format).c_str(), args...);
            return buffer.data();
        }

        void uppercaseFirst(std::string &value)
        {
            if (!value.empty())
            {
                value[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(value[0])));
            }
        }

        std::int16_t add16(std::int16_t left, std::int32_t right)
        {
            return static_cast<std::int16_t>(static_cast<std::uint16_t>(left) + static_cast<std::uint16_t>(right));
        }

        std::int16_t subtract16(std::int16_t left, std::int32_t right)
        {
            return static_cast<std::int16_t>(static_cast<std::uint16_t>(left) - static_cast<std::uint16_t>(right));
        }

        // Native ADD/SUB predicates use the signed interpretation of a wrapped DWORD.
        // Keep the wrap explicit: signed C++ overflow can erase the original branch.
        std::int32_t signed32(std::uint32_t bits)
        {
            return bits <= 0x7fffffffu ? static_cast<std::int32_t>(bits)
                                       : -1 - static_cast<std::int32_t>(0xffffffffu - bits);
        }

        std::int32_t add32(std::int32_t left, std::int32_t right)
        {
            return signed32(static_cast<std::uint32_t>(left) + static_cast<std::uint32_t>(right));
        }

        std::int32_t subtract32(std::int32_t left, std::int32_t right)
        {
            return signed32(static_cast<std::uint32_t>(left) - static_cast<std::uint32_t>(right));
        }

        std::int32_t upkeepValue(const SpellRecord &spell, int slot, std::int32_t fallback)
        {
            return spell.abilityValues[slot] != 0 ? spell.abilityValues[slot] : fallback;
        }

        std::int32_t firstAbilityValue(const SpellRecord &spell, std::uint16_t abilityId)
        {
            for (int slot = 0; slot < 10; ++slot)
            {
                if (spell.abilityIds[slot] == abilityId)
                {
                    return spell.abilityValues[slot];
                }
            }
            return 0;
        }

        std::int32_t adjustedDuration(std::int32_t rounds, const SpellRecord &spell, const PlayerRecord *caster,
                                      CastSpellApplicationRuntime &runtime)
        {
            if (!caster)
            {
                return rounds;
            }
            const auto level = spell.durationLevelCapAtA2 > 0 && caster->level > spell.durationLevelCapAtA2
                                   ? static_cast<std::int32_t>(spell.durationLevelCapAtA2)
                                   : static_cast<std::int32_t>(caster->level);
            if (spell.levelsPerDurationIncreaseAtF9 != 0)
            {
                rounds =
                    add32(rounds, signed32(static_cast<std::uint32_t>(level / spell.levelsPerDurationIncreaseAtF9) *
                                           static_cast<std::uint32_t>(spell.durationIncreaseAtF8)));
            }
            const auto maximum = signed32(static_cast<std::uint32_t>(static_cast<std::int32_t>(spell.unknownAtCA)) *
                                          static_cast<std::uint32_t>(level));
            if (maximum > rounds)
            {
                rounds = runtime.genrdn(rounds, add32(maximum, 1));
            }
            const auto modifier = runtime.get_user_ability_value(0xa6, -1, caster, 0, nullptr);
            // Both original caster paths use LEA, low-DWORD IMUL, then signed IDIV.
            // Preserve that wrap before division instead of overflowing signed C++.
            const auto product =
                signed32(static_cast<std::uint32_t>(add32(modifier, 100)) * static_cast<std::uint32_t>(rounds));
            return product / 100;
        }

    } // namespace

    // 0043e433. Player-caster spell output has independent caster, target, and
    // room paths. The two shared told bytes suppress repeated caster/room output
    // while still allowing every target to receive its message.
    void display_spell_success(int casterUser, int targetUser, const SpellRecord *spell, const PlayerRecord *caster,
                               const char *targetName, std::int32_t value, SpellToldFlags &told, SpellRecords &spells,
                               MessageCache &messages, PlayerSpellDisplayRuntime &runtime)
    {
        if (!spell || !caster)
        {
            return;
        }

        std::string casterTemplate = "You cast %s on %s.";
        std::string targetTemplate = "%s cast %s on you.";
        std::string roomTemplate = "%s cast %s on %s.";
        if (spell->castMessageAtEC != 0)
        {
            if (const auto *message = messages.get_message_data(spell->castMessageAtEC))
            {
                casterTemplate = message_line(*message, 1);
                targetTemplate = message_line(*message, 2);
                roomTemplate = message_line(*message, 3);
            }
        }

        std::string ability115Target;
        const auto message115 = get_spell_ability_value(115, 0, spell, spells);
        if (message115 != 0)
        {
            if (const auto *message = messages.get_message_data(static_cast<std::uint32_t>(message115)))
            {
                ability115Target = message_line(*message, 3);
            }
        }

        std::string ability120Caster;
        std::string ability120Target;
        std::string ability120Room;
        const auto message120 = get_spell_ability_value(120, 0, spell, spells);
        if (message120 != 0)
        {
            if (const auto *message = messages.get_message_data(static_cast<std::uint32_t>(message120)))
            {
                ability120Caster = message_line(*message, 1);
                ability120Target = message_line(*message, 2);
                ability120Room = message_line(*message, 3);
            }
        }

        const bool hideTarget =
            spell->targetTypeAtCC == 3 || (spell->targetTypeAtCC >= 9 && spell->targetTypeAtCC <= 13);
        const char *renderedTarget = hideTarget || !targetName ? "" : targetName;
        const bool restorative = spell->typeAtC4 == 3;
        const bool alternateArguments = (spell->flagsAtA4 & 1U) != 0;
        constexpr std::string_view clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";

        if (told.at485964 == 0 && !casterTemplate.empty() && casterUser >= 0)
        {
            told.at485964 = 1;
            runtime.append(clearLine);
            runtime.append(runtime.spellColour(caster->colourModeAt7D0, restorative));
            if (!ability120Caster.empty())
            {
                runtime.append(formatSpellTemplate(ability120Caster, renderedTarget));
                runtime.append("\r");
            }
            // One native prf: the format is the template with a CR appended (sprintf "%s\r").
            const std::string format = casterTemplate + "\r";
            if (alternateArguments)
            {
                runtime.append(formatSpellTemplate(format, renderedTarget, value));
            }
            else
            {
                runtime.append(formatSpellTemplate(format, spell->name, renderedTarget, value));
            }
            runtime.prfPrompt(casterUser);
            runtime.tell_user(casterUser);
        }

        if (targetUser >= 0)
        {
            if (const auto *target = runtime.get_player(targetUser))
            {
                runtime.append(clearLine);
                runtime.append(runtime.spellColour(target->colourModeAt7D0, restorative));
                if (targetUser != casterUser)
                {
                    if (!ability120Target.empty())
                    {
                        runtime.append(formatSpellTemplate(ability120Target, caster->name));
                        runtime.append("\r");
                    }
                    if (!targetTemplate.empty())
                    {
                        const std::string format = targetTemplate + "\r"; // one native prf
                        if (alternateArguments)
                        {
                            runtime.append(formatSpellTemplate(format, value));
                        }
                        else
                        {
                            runtime.append(formatSpellTemplate(format, caster->name, spell->name, value));
                        }
                    }
                }
                if (!ability115Target.empty())
                {
                    runtime.append(ability115Target + "\r"); // one native prf("%s\r")
                }
                if (targetUser != casterUser)
                {
                    runtime.prfPrompt(targetUser);
                }
                runtime.tell_user(targetUser);
            }
        }

        if (told.at485965 == 0 && !roomTemplate.empty())
        {
            told.at485965 = 1;
            runtime.append(clearLine);
            if (!ability120Room.empty())
            {
                runtime.append(formatSpellTemplate(ability120Room, caster->name, renderedTarget));
                runtime.append("\r");
            }
            const std::string descriptor = get_damage_descriptor(value);
            const std::string format = roomTemplate + "\r"; // one native prf
            if (alternateArguments)
            {
                runtime.append(formatSpellTemplate(format, renderedTarget, descriptor.c_str()));
            }
            else
            {
                runtime.append(
                    formatSpellTemplate(format, caster->name, spell->name, renderedTarget, descriptor.c_str()));
            }
            runtime.tell_room(caster->mapNumber, caster->roomNumber, casterUser, targetUser, 0, 1, 1,
                              restorative ? 6 : 7);
        }
    }

    // 00425a5c. WCCMSG2 records are used as selected templates: the spell's cast
    // message contributes lines two and three, while abilities 115 and 120 select
    // independent supplemental records.
    void monster_display_spell_success(int targetUser, const SpellRecord &spell, const MonsterRecord &caster,
                                       const char *targetName, std::int32_t value, SpellRecords &spells,
                                       MessageCache &messages, MonsterSpellDisplayRuntime &runtime)
    {
        std::string targetTemplate = "%s cast %s on you.";
        std::string roomTemplate = "%s cast %s on %s.";
        if (spell.castMessageAtEC != 0)
        {
            if (const auto *message = messages.get_message_data(spell.castMessageAtEC))
            {
                targetTemplate = message_line(*message, 2);
                roomTemplate = message_line(*message, 3);
            }
        }

        std::string ability115Target;
        const auto message115 = get_spell_ability_value(115, 0, &spell, spells);
        if (message115 != 0)
        {
            if (const auto *message = messages.get_message_data(static_cast<std::uint32_t>(message115)))
            {
                ability115Target = message_line(*message, 3);
            }
        }
        std::string ability120Target;
        std::string ability120Room;
        const auto message120 = get_spell_ability_value(120, 0, &spell, spells);
        if (message120 != 0)
        {
            if (const auto *message = messages.get_message_data(static_cast<std::uint32_t>(message120)))
            {
                ability120Target = message_line(*message, 2);
                ability120Room = message_line(*message, 3);
            }
        }

        constexpr auto clearBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                        "\x1b[[\x1b[1;31m| \b \b \b \b]";
        const bool alternateArguments = (spell.flagsAtA4 & 1U) != 0;
        const bool validTarget = targetUser >= 0 && targetUser < runtime.terminalCount();
        if (validTarget)
        {
            runtime.append(clearBrightRed);
            if (!ability120Target.empty())
            {
                runtime.append(formatSpellTemplate(ability120Target, caster.name));
                runtime.append("\r");
            }
            if (!targetTemplate.empty())
            {
                // One native prf: the format is the template with a CR appended (00425b84 sprintf "%s\r").
                std::string format = targetTemplate + "\r";
                if (alternateArguments)
                {
                    // 00425b72: uppercase the format before interpolation. A
                    // leading %c therefore retains the supplied character's case.
                    uppercaseFirst(format);
                    runtime.append(formatSpellTemplate(format, value));
                }
                else
                {
                    auto text = formatSpellTemplate(format, caster.name, spell.name, value);
                    uppercaseFirst(text);
                    runtime.append(text);
                }
            }
            if (!ability115Target.empty())
            {
                // One native prf("%s\r").
                runtime.append(ability115Target + "\r");
            }
            runtime.prfPrompt(targetUser);
            runtime.tell_user(targetUser);
        }

        runtime.append(clearBrightRed);
        if (!ability120Room.empty())
        {
            runtime.append(formatSpellTemplate(ability120Room, caster.name, targetName ? targetName : ""));
            runtime.append("\r");
        }
        if (!roomTemplate.empty())
        {
            const std::string descriptor = get_damage_descriptor(value);
            // One native prf("%s", buffer): the format is the template with a CR appended.
            const std::string format = roomTemplate + "\r";
            // 00425c25/00425dfa: both branches pass four strings. The alternate
            // branch supplies literal stars in slots three and four, no integer.
            std::string text =
                alternateArguments
                    ? formatSpellTemplate(format, targetName ? targetName : "", descriptor.c_str(), "*", "*")
                    : formatSpellTemplate(format, caster.name, spell.name, targetName ? targetName : "",
                                          descriptor.c_str());
            uppercaseFirst(text);
            runtime.append(text);
        }
        runtime.tell_room(caster.mapNumber, caster.roomNumber, -1, targetUser, 0, 1, 1, 0xff);
    }

    namespace
    {

        void displayCastFailure(int user, const SpellRecord *spell, CastSpellApplicationRuntime &runtime)
        {
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                           "\x1b[[\x1b[0;36m| \b \b \b \b]");
            // One prf("You attempt to cast %s, but fail.\r") in both add_cast_spell_to_user and
            // add_cast_spell_to_monster.
            runtime.append(std::string("You attempt to cast ") + (spell ? spell->name : "") + ", but fail.\r");
            runtime.prfPrompt(user);
            runtime.tell_user(user);
        }

    } // namespace

    // 004262d6. Existing IDs are refreshed in place; otherwise the first empty
    // slot is used. Monster dirty state is set for either successful path.
    int add_monster_active_spell(MonsterRecord *monster, const std::uint16_t *spellNumber, std::int16_t rounds,
                                 std::int16_t value)
    {
        if (!monster || !spellNumber)
        {
            return -1;
        }
        for (int slot = 0; slot < 5; ++slot)
        {
            if (monster->activeSpells[slot] != *spellNumber)
            {
                continue;
            }
            monster->activeSpellRounds[slot] = rounds;
            monster->activeSpellValues[slot] = value;
            monster->dirty = 1;
            return slot;
        }
        for (int slot = 0; slot < 5; ++slot)
        {
            if (monster->activeSpells[slot] != 0)
            {
                continue;
            }
            monster->activeSpells[slot] = *spellNumber;
            monster->activeSpellRounds[slot] = rounds;
            monster->activeSpellValues[slot] = value;
            monster->dirty = 1;
            return slot;
        }
        return -1;
    }

    // 0043eb53. Player targets have ten active slots. Existing effects are either
    // rejected with -2 or overwritten according to replaceExisting.
    int add_cast_spell_to_user(int targetUser, std::uint32_t spellNumber, std::int32_t rounds, std::int32_t value,
                               const SpellRecord *spell, int casterUser, const PlayerRecord *caster,
                               bool replaceExisting, PlayerRecords &players, CastSpellApplicationRuntime &runtime)
    {
        auto *target = players.get_player(targetUser);
        if (target && spell)
        {
            rounds = adjustedDuration(rounds, *spell, caster, runtime);
            for (int slot = 0; slot < 10; ++slot)
            {
                if (target->activeSpells[slot] != spellNumber)
                {
                    continue;
                }
                if (!replaceExisting)
                {
                    if (!runtime.failureMessageAlreadyTold() && casterUser >= 0)
                    {
                        displayCastFailure(casterUser, spell, runtime);
                    }
                    return -2;
                }
                target->activeSpellValues[slot] = static_cast<std::int16_t>(value);
                target->activeSpellRounds[slot] = static_cast<std::int16_t>(rounds);
                if (target->movementBlockAt5F6 == 0)
                {
                    runtime.displaySpellSuccess(casterUser, targetUser, *spell, caster, target->name, value);
                }
                return slot;
            }
            for (int slot = 0; slot < 10; ++slot)
            {
                if (target->activeSpells[slot] != 0)
                {
                    continue;
                }
                target->activeSpells[slot] = static_cast<std::uint16_t>(spellNumber);
                target->activeSpellRounds[slot] = static_cast<std::int16_t>(rounds);
                target->activeSpellValues[slot] = static_cast<std::int16_t>(value);
                if (target->movementBlockAt5F6 == 0)
                {
                    runtime.displaySpellSuccess(casterUser, targetUser, *spell, caster, target->name, value);
                }
                return slot;
            }
        }
        if (!runtime.failureMessageAlreadyTold() && casterUser >= 0)
        {
            displayCastFailure(casterUser, spell, runtime);
        }
        return -1;
    }

    // 0043ed64. Monster targets have five slots, always refresh an existing
    // effect, and mark the cached monster dirty on either successful path.
    int add_cast_spell_to_monster(std::uint32_t monsterNumber, std::uint32_t spellNumber, std::int32_t rounds,
                                  std::int32_t value, const SpellRecord *spell, int casterUser,
                                  const PlayerRecord *caster, MonsterRecords &monsters,
                                  CastSpellApplicationRuntime &runtime)
    {
        auto *target = const_cast<MonsterRecord *>(monsters.get_monster_data(monsterNumber));
        if (!target || !spell)
        {
            return -1;
        }
        rounds = adjustedDuration(rounds, *spell, caster, runtime);

        for (int slot = 0; slot < 5; ++slot)
        {
            if (target->activeSpells[slot] != spellNumber)
            {
                continue;
            }
            target->activeSpellRounds[slot] = static_cast<std::int16_t>(rounds);
            target->activeSpellValues[slot] = static_cast<std::int16_t>(value);
            target->dirty = 1;
            runtime.displaySpellSuccess(casterUser, -1, *spell, caster, target->name, value);
            return slot;
        }
        for (int slot = 0; slot < 5; ++slot)
        {
            if (target->activeSpells[slot] != 0)
            {
                continue;
            }
            target->activeSpells[slot] = static_cast<std::uint16_t>(spellNumber);
            target->activeSpellRounds[slot] = static_cast<std::int16_t>(rounds);
            target->activeSpellValues[slot] = static_cast<std::int16_t>(value);
            target->dirty = 1;
            runtime.displaySpellSuccess(casterUser, -1, *spell, caster, target->name, value);
            return slot;
        }
        if (!runtime.failureMessageAlreadyTold())
        {
            displayCastFailure(casterUser, spell, runtime);
        }
        return -1;
    }

    // 0043fca7. Invalid cached spell IDs are cleared while scanning. The first
    // valid spell whose duration field is six is terminated and ends the scan.
    void terminate_first_duration_six_spell(int user, PlayerRecord *player, SpellRecords &spells,
                                            PlayerSpellTerminationRuntime &runtime)
    {
        if (!player)
        {
            return;
        }
        for (int slot = 0; slot < 10; ++slot)
        {
            if (player->activeSpells[slot] == 0)
            {
                continue;
            }
            const auto *spell = spells.get_spell_data(player->activeSpells[slot]);
            if (!spell)
            {
                player->activeSpells[slot] = 0;
                player->activeSpellValues[slot] = 0;
                player->activeSpellRounds[slot] = 0;
                continue;
            }
            if (spell->modifierTypeAtD0 != 6)
            {
                continue;
            }
            const auto value = player->activeSpellValues[slot];
            player->activeSpells[slot] = 0;
            player->activeSpellValues[slot] = 0;
            player->activeSpellRounds[slot] = 0;
            runtime.terminatePlayerSpell(user, *player, *spell, value, true);
            return;
        }
    }

    // 00425ea6. Empty-slot selection deliberately retains the final empty slot.
    int monster_add_cast_spell_to_user(int user, std::uint32_t spellNumber, std::int16_t rounds, std::int32_t value,
                                       const SpellRecord *spell, const MonsterRecord *caster, bool replaceWithStronger,
                                       PlayerRecords &players, MonsterSpellSuccessRuntime &runtime)
    {
        auto *player = players.get_player(user);
        if (!player || !spell || !caster)
        {
            return -1;
        }

        int empty = -1;
        for (int slot = 0; slot < 10; ++slot)
        {
            if (player->activeSpells[slot] == spellNumber)
            {
                if (replaceWithStronger && player->activeSpellValues[slot] < value)
                {
                    player->activeSpellValues[slot] = static_cast<std::int16_t>(value);
                    player->activeSpellRounds[slot] = rounds;
                    runtime.monsterDisplaySpellSuccess(user, *spell, *caster, player->name, value);
                    return slot;
                }
                return -2;
            }
            if (player->activeSpells[slot] == 0)
            {
                empty = slot;
            }
        }
        if (empty == -1)
        {
            return -1;
        }

        player->activeSpells[empty] = static_cast<std::uint16_t>(spellNumber);
        player->activeSpellRounds[empty] = rounds;
        player->activeSpellValues[empty] = static_cast<std::int16_t>(value);
        runtime.monsterDisplaySpellSuccess(user, *spell, *caster, player->name, value);
        return empty;
    }

    // 004260ac. Monster-origin room spells target active opted-in players in the
    // caster's room and scale their base value by a resistance ability.
    bool monster_add_duration_spell_to_room(const SpellRecord *spell, std::int32_t baseValue,
                                            const MonsterRecord *caster, MonsterRoomDurationRuntime &runtime)
    {
        if (!spell || !caster)
        {
            return false;
        }
        const auto spellNumber = spell->number;
        bool anyApplied = false;
        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, runtime))
            {
                continue;
            }
            auto *target = runtime.get_player(user);
            if (!target || target->roomNumber != caster->roomNumber || target->mapNumber != caster->mapNumber ||
                (target->flagsAt7C8 & 0x0010u) == 0)
            {
                continue;
            }

            std::int32_t value = baseValue;
            if (spell->typeAtC4 < 3)
            {
                std::uint32_t resistanceAbility = 0;
                switch (spell->modifierTypeAtD0)
                {
                case 0:
                    resistanceAbility = 3;
                    break;
                case 1:
                    resistanceAbility = 5;
                    break;
                case 2:
                    resistanceAbility = 0x41;
                    break;
                case 3:
                    resistanceAbility = 0x42;
                    break;
                case 5:
                    resistanceAbility = 0x93;
                    break;
                case 6:
                    resistanceAbility = 0x15;
                    break;
                default:
                    break;
                }
                if (resistanceAbility != 0)
                {
                    const auto resistance = runtime.get_user_ability_value(resistanceAbility, -1, target, 0, nullptr);
                    // One-operand imul then cdq: the low 32 bits of the product, divided toward zero.
                    value = static_cast<std::int32_t>(static_cast<std::uint32_t>(100 - resistance) *
                                                      static_cast<std::uint32_t>(baseValue)) /
                            100;
                }
            }

            const int result =
                runtime.addCastSpellToUser(user, spellNumber, spell->durationAtCE, value, spell, caster, true);
            if (result < 0)
            {
                if (!anyApplied)
                {
                    return false;
                }
            }
            else
            {
                anyApplied = true;
            }
            spell = runtime.get_spell_data(spellNumber);
        }
        return anyApplied;
    }

    // 0043f6dd. Player targets use get_spell_random_modifier. Eligible monster
    // targets use the resistance ability selected by modifierTypeAtD0.
    void add_duration_spell_to_room(const SpellRecord *spell, std::int32_t baseValue, int casterUser,
                                    DurationSpellRuntime &runtime)
    {
        auto &targeting = static_cast<TargetValidationRuntime &>(runtime);
        auto &application = static_cast<CastSpellApplicationRuntime &>(runtime);
        auto *caster = targeting.get_player(casterUser);
        if (!caster || !spell)
        {
            return;
        }

        for (int targetUser = 0; targetUser < targeting.terminalCount(); ++targetUser)
        {
            if (!is_active_game_user(targetUser, targeting))
            {
                continue;
            }
            auto *target = targeting.get_player(targetUser);
            bool givesEvil = false;
            if (!target || !runtime.validTarget(spell, caster, target, casterUser, targetUser, &givesEvil) ||
                (target->flagsAt7C8 & 0x0010u) == 0)
            {
                continue;
            }

            const auto modifier = runtime.spellRandomModifier(*spell, target);
            // One-operand imul then cdq: the low 32 bits of the product, divided toward zero.
            const auto value = static_cast<std::int32_t>(static_cast<std::uint32_t>(100 - modifier) *
                                                         static_cast<std::uint32_t>(baseValue)) /
                               100;
            if (runtime.debugSpellApplications(casterUser))
            {
                // One prf("Adding spell to %s\r", name) in the DLL.
                targeting.append(std::string("Adding spell to ") + target->name + '\r');
                targeting.tell_user(casterUser);
            }
            runtime.addCastSpellToUser(targetUser, spell->number, spell->durationAtCE, value, spell, casterUser, caster,
                                       true);
        }

        switch (spell->targetTypeAtCC)
        {
        case 3:
        case 5:
        case 9:
        case 11:
        case 12:
            break;
        default:
            return;
        }
        auto *room = targeting.get_room_data(caster->roomNumber, caster->mapNumber);
        if (!room)
        {
            return;
        }

        for (const auto monsterNumber : room->monsterIds)
        {
            if (monsterNumber == 0)
            {
                continue;
            }
            bool ownedByOther = false;
            if (!runtime.validMonsterTarget(spell, caster, monsterNumber, &ownedByOther))
            {
                continue;
            }

            std::int32_t value = baseValue;
            if (spell->typeAtC4 < 3)
            {
                std::uint32_t resistanceAbility = 0;
                switch (spell->modifierTypeAtD0)
                {
                case 0:
                    resistanceAbility = 3;
                    break;
                case 1:
                    resistanceAbility = 5;
                    break;
                case 2:
                    resistanceAbility = 0x41;
                    break;
                case 3:
                    resistanceAbility = 0x42;
                    break;
                case 5:
                    resistanceAbility = 0x93;
                    break;
                case 6:
                    resistanceAbility = 0x15;
                    break;
                default:
                    break;
                }
                if (resistanceAbility != 0)
                {
                    const auto resistance = runtime.monsterAbilityValue(resistanceAbility, monsterNumber);
                    // One-operand imul then cdq: the low 32 bits of the product, divided toward zero.
                    value = static_cast<std::int32_t>(static_cast<std::uint32_t>(100 - resistance) *
                                                      static_cast<std::uint32_t>(baseValue)) /
                            100;
                }
            }
            runtime.addCastSpellToMonster(monsterNumber, spell->number, spell->durationAtCE, value, spell, casterUser,
                                          caster);
        }
    }

    // 00474811. This is the room-to-player companion of the monster interpreter
    // below. It deliberately keeps the shared applied flag and destination values
    // in the runtime because the outer 0047572f body consumes them after all ten
    // slots have run.
    void apply_room_spell_ability_to_user(int user, PlayerRecord &player, const SpellRecord &suppliedSpell,
                                          int abilitySlot, std::int32_t value, RoomCastRuntime &runtime)
    {
        const auto originalSpellNumber = suppliedSpell.number;
        const SpellRecord *spell = &suppliedSpell;
        const bool startedAlive = player.healthAtB0 > 0;
        bool addDuration = false;
        bool displayImmediate = false;

        const MessageRecord *castMessage = nullptr;
        if (spell->castMessageAtEC != 0)
        {
            castMessage = runtime.roomMessageCache().get_message_data(spell->castMessageAtEC);
        }

        const auto standardTarget = [&]
        {
            return spell->targetTypeAtCC == 0 || spell->targetTypeAtCC == 2 || spell->targetTypeAtCC == 6 ||
                   spell->targetTypeAtCC == 8;
        };
        const auto attributeTarget = [&] { return standardTarget() || spell->targetTypeAtCC == 1; };
        const auto knockDownIfCrossed = [&]
        {
            if (player.healthAtB0 < 1 && startedAlive)
            {
                runtime.knockPlayerDown(player);
            }
        };
        const auto reloadSpell = [&] { spell = runtime.get_spell_data(originalSpellNumber); };
        const auto addAttributeDuration = [&](std::uint16_t &attribute)
        {
            if (!attributeTarget() || spell->durationAtCE == 0)
            {
                return;
            }
            if (runtime.roomAbilityApplied() || runtime.addRoomDurationSpell(user, *spell, value, false) >= 0)
            {
                runtime.setRoomAbilityApplied(true);
                attribute = static_cast<std::uint16_t>(attribute + static_cast<std::uint16_t>(value));
                runtime.calculateSecondaryStats(user, 2);
            }
            reloadSpell();
        };

        const auto ability = spell->abilityIds[abilitySlot];
        switch (ability)
        {
        case 0:
        case 6:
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
            if (!standardTarget())
            {
                break;
            }
            if (spell->durationAtCE == 0)
            {
                player.healthAtB0 = subtract16(player.healthAtB0, value);
                displayImmediate = true;
                knockDownIfCrossed();
            }
            else
            {
                addDuration = true;
            }
            break;

        case 8:
            if (!standardTarget() || spell->durationAtCE != 0)
            {
                break;
            }
            player.healthAtB0 = subtract16(player.healthAtB0, value);
            displayImmediate = true;
            knockDownIfCrossed();
            break;

        case 11:
            if (!standardTarget())
            {
                break;
            }
            if (spell->durationAtCE == 0)
            {
                player.energyAtBA = static_cast<std::uint16_t>(player.energyAtBA + static_cast<std::uint16_t>(value));
                displayImmediate = true;
            }
            else
            {
                addDuration = true;
            }
            break;

        case 12:
            if (!standardTarget() || spell->durationAtCE != 0)
            {
                break;
            }
            displayImmediate = true;
            if (const auto generated =
                    runtime.generateMonster(player.roomNumber, player.mapNumber, -1, value, 0, 65000, -1, 0, true))
            {
                if (auto *monster = runtime.mutableMonsterData(generated))
                {
                    // TODO: fix (native behavior): strcpy assumes the player's
                    // fixed 30-byte name field is terminated before copying into
                    // the equally sized monster owner field.
                    std::strcpy(monster->ownerName, player.name);
                    monster->attackBlockAt116 = 0;
                }
            }
            break;

        case 15:
            if (!standardTarget())
            {
                break;
            }
            if (spell->durationAtCE == 0)
            {
                player.spellCounterAtCE = add16(player.spellCounterAtCE, value);
            }
            else
            {
                addDuration = true;
            }
            break;

        case 16:
            if (!standardTarget())
            {
                break;
            }
            if (spell->durationAtCE == 0)
            {
                player.spellCounterAtD0 = add16(player.spellCounterAtD0, value);
            }
            else
            {
                addDuration = true;
            }
            break;

        case 17:
        {
            if (!standardTarget())
            {
                break;
            }
            const auto factor =
                std::max<std::int32_t>(150 - static_cast<std::uint16_t>(player.magicResistanceCopy), 25);
            // IMUL's low DWORD is sign-extended by CDQ before the signed /100.
            value = signed32(static_cast<std::uint32_t>(value) * static_cast<std::uint32_t>(factor)) / 100;
            player.healthAtB0 = subtract16(player.healthAtB0, value);
            displayImmediate = true;
            knockDownIfCrossed();
            break;
        }

        case 18:
            if (!standardTarget())
            {
                break;
            }
            if (spell->durationAtCE == 0)
            {
                const auto signedMaximum = static_cast<std::int16_t>(player.maximumHitPoints);
                if (static_cast<std::int32_t>(signedMaximum) < static_cast<std::int32_t>(player.healthAtB0) + value)
                {
                    value = static_cast<std::int32_t>(signedMaximum) - static_cast<std::int32_t>(player.healthAtB0);
                }
                player.healthAtB0 = add16(player.healthAtB0, value);
                displayImmediate = true;
            }
            else
            {
                addDuration = true;
            }
            break;

        case 19:
            // 00475165 asks user_has_ability (0043d570), not the value getter.
            if (!standardTarget() || runtime.userHasAbility(0x15, -1, &player))
            {
                break;
            }
            if (player.spellStateAtBE < value)
            {
                player.spellStateAtBE = static_cast<std::int16_t>(value);
            }
            if (spell->durationAtCE == 0)
            {
                displayImmediate = true;
            }
            else
            {
                addDuration = true;
            }
            break;

        case 20:
            if (!standardTarget())
            {
                break;
            }
            if (spell->durationAtCE == 0)
            {
                // 0043fca7 runs before the direct poison reduction.
                terminate_first_duration_six_spell(user, &player, runtime, runtime);
                player.spellStateAtBE = subtract16(player.spellStateAtBE, value);
                if (player.spellStateAtBE < 0)
                {
                    player.spellStateAtBE = 0;
                }
                displayImmediate = true;
            }
            else
            {
                addDuration = true;
            }
            break;

        case 44:
            addAttributeDuration(player.effectiveIntellect);
            break;
        case 45:
            addAttributeDuration(player.effectiveWillpower);
            break;
        case 46:
            addAttributeDuration(player.effectiveStrength);
            break;
        case 47:
            addAttributeDuration(player.effectiveHealth);
            break;
        case 48:
            addAttributeDuration(player.effectiveAgility);
            break;
        case 49:
            addAttributeDuration(player.effectiveCharm);
            break;

        case 73:
            if (!standardTarget() || spell->durationAtCE != 0)
            {
                break;
            }
            displayImmediate = true;
            for (int slot = 0; slot < 10; ++slot)
            {
                const auto activeNumber = player.activeSpells[slot];
                if (activeNumber == 0)
                {
                    continue;
                }
                const auto *active = runtime.get_spell_data(activeNumber);
                if (!active)
                {
                    player.activeSpells[slot] = 0;
                    player.activeSpellValues[slot] = 0;
                    player.activeSpellRounds[slot] = 0;
                    continue;
                }
                if (value != -1 && !spell_has_ability(static_cast<std::uint32_t>(value), 0, active, runtime))
                {
                    continue;
                }
                const auto activeValue = player.activeSpellValues[slot];
                player.activeSpells[slot] = 0;
                player.activeSpellValues[slot] = 0;
                player.activeSpellRounds[slot] = 0;
                runtime.terminatePlayerSpell(user, player, *active, activeValue, true);
            }
            reloadSpell();
            break;

        case 81:
            if (!standardTarget() || spell->durationAtCE != 0)
            {
                break;
            }
            displayImmediate = true;
            for (int slot = 0; slot < 10; ++slot)
            {
                const auto activeNumber = player.activeSpells[slot];
                if (activeNumber == 0)
                {
                    continue;
                }
                const auto *active = runtime.get_spell_data(activeNumber);
                if (!active)
                {
                    player.activeSpells[slot] = 0;
                    player.activeSpellValues[slot] = 0;
                    player.activeSpellRounds[slot] = 0;
                    continue;
                }
                bool matching = false;
                for (const auto activeAbility : active->abilityIds)
                {
                    if (activeAbility == 74 || activeAbility == 75)
                    {
                        matching = true;
                        break;
                    }
                }
                if (!matching)
                {
                    continue;
                }
                const auto activeValue = player.activeSpellValues[slot];
                player.activeSpells[slot] = 0;
                player.activeSpellValues[slot] = 0;
                player.activeSpellRounds[slot] = 0;
                runtime.terminatePlayerSpell(user, player, *active, activeValue, true);
            }
            reloadSpell();
            break;

        case 84:
            if ((spell->targetTypeAtCC != 1 && spell->targetTypeAtCC != 2 && spell->targetTypeAtCC != 6) ||
                spell->durationAtCE != 0)
            {
                break;
            }
            displayImmediate = true;
            for (const auto itemNumber : player.wornItems)
            {
                if (itemNumber == 0)
                {
                    continue;
                }
                const auto *item = runtime.get_item_data(itemNumber);
                if (item && item_has_ability(0x52, 0, item, runtime))
                {
                    runtime.removeArmour(user, item->name, true);
                }
            }
            break;

        case 85:
            if (player.weaponHand != 0)
            {
                const auto *item = runtime.get_item_data(player.weaponHand);
                if (item && get_item_ability_value(0x56, 0, item, runtime) < value)
                {
                    unequip_apply_item_abilities(user, &player, item);
                    player.weaponHand = 0;
                    std::int32_t removedUses = 0;
                    if (runtime.removeInventoryItem(user, item->number, removedUses))
                    {
                        // One prf("Your %s has been shattered!\r", name) in the DLL.
                        runtime.append(std::string("Your ") + item->name + " has been shattered!\r");
                        runtime.prfPrompt(user);
                        runtime.tell_user(user);
                    }
                    runtime.calculateSecondaryStats(user, 2);
                }
            }
            break;

        case 88:
            if (!attributeTarget() || spell->durationAtCE == 0)
            {
                break;
            }
            if (runtime.roomAbilityApplied() || runtime.addRoomDurationSpell(user, *spell, value, false) >= 0)
            {
                runtime.setRoomAbilityApplied(true);
                player.maximumHitPoints =
                    static_cast<std::uint16_t>(player.maximumHitPoints + static_cast<std::uint16_t>(value));
                player.healthAtB0 = add16(player.healthAtB0, value);
                runtime.calculateSecondaryStats(user, 2);
            }
            reloadSpell();
            break;

        case 95:
            if (!standardTarget() || spell->durationAtCE != 0)
            {
                break;
            }
            if (player.healthAtB0 < 0)
            {
                value = -runtime.deathHealthThreshold();
            }
            else
            {
                value = static_cast<std::int32_t>(player.healthAtB0) - runtime.deathHealthThreshold() + 1;
            }
            player.healthAtB0 = subtract16(player.healthAtB0, value);
            displayImmediate = true;
            knockDownIfCrossed();
            break;

        case 140:
            runtime.setPendingDestinationRoom(static_cast<std::uint32_t>(value));
            break;
        case 141:
            runtime.setPendingDestinationMap(static_cast<std::uint32_t>(value));
            break;
        case 143:
            runtime.destroyRoomItem(player.roomNumber, player.mapNumber, static_cast<std::uint32_t>(value));
            break;
        case 148:
            runtime.performTextBlockAsSpecialCommand(user, value);
            break;

        case 150:
            if (!standardTarget())
            {
                break;
            }
            if (spell->durationAtCE == 0)
            {
                if (static_cast<std::int32_t>(player.maximumMana) <
                    static_cast<std::int32_t>(player.currentMana) + value)
                {
                    value =
                        static_cast<std::int32_t>(player.maximumMana) - static_cast<std::int32_t>(player.currentMana);
                }
                player.currentMana = add16(player.currentMana, value);
                if (player.currentMana < 0)
                {
                    player.currentMana = 0;
                }
                displayImmediate = true;
            }
            else
            {
                addDuration = true;
            }
            break;

        case 157:
            runtime.transferRoomContents(player.roomNumber, player.mapNumber, static_cast<std::uint32_t>(value));
            break;

        default:
            if (spell->durationAtCE != 0)
            {
                addDuration = true;
            }
            break;
        }

        constexpr const char *fallback = "%s cast %s on you for %d damage.\r";
        if (addDuration && !runtime.roomAbilityApplied())
        {
            runtime.addRoomDurationSpell(user, *spell, value, true);
            const char *format = castMessage ? castMessage->line2 : fallback;
            display_room_spell_result(format, user, spell, value, runtime, runtime.roomMessageCache(), runtime);
            runtime.setRoomAbilityApplied(true);
        }
        if (displayImmediate && !runtime.roomAbilityApplied())
        {
            const char *format = castMessage ? castMessage->line2 : fallback;
            display_room_spell_result(format, user, spell, value, runtime, runtime.roomMessageCache(), runtime);
        }
    }

    // 0047572f. Room-triggered spells apply each nonzero spell ability through the
    // shared ability interpreter. That interpreter may evict the spell cache slot,
    // so the spell is reacquired after every application.
    void room_cast_on_user(int user, std::uint16_t spellNumber, RoomCastRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        auto *spell = runtime.get_spell_data(spellNumber);
        if (!player || !spell)
        {
            return;
        }

        // 00475773 calls the presence predicate before rereading the type byte.
        if (static_cast<std::uint8_t>(spell->resistanceTypeAtC6) == 2 ||
            (runtime.userHasAbility(0x33, -1, player) && static_cast<std::uint8_t>(spell->resistanceTypeAtC6) == 1))
        {
            const auto roll = runtime.genrdn(1, 100);
            const auto resistance =
                std::min<std::int32_t>(static_cast<std::uint16_t>(player->magicResistanceCopy) / 2, 97);
            if (roll <= resistance)
            {
                return;
            }
        }
        if (runtime.wornItemHasAbility(player, spellNumber))
        {
            return;
        }

        const auto modifier = runtime.spellRandomModifier(*spell, player);
        auto minimum = static_cast<std::int32_t>(spell->minimumValueAtC0);
        const auto maximum = static_cast<std::int32_t>(spell->maximumValueAtC2);
        if (maximum < minimum)
        {
            minimum = maximum;
        }
        const auto rolled =
            static_cast<std::uint32_t>(runtime.genrdn(0, maximum - minimum + 1)) + static_cast<std::uint32_t>(minimum);
        // IMUL's low DWORD is sign-extended by CDQ before the signed /100.
        const auto product = (100u - static_cast<std::uint32_t>(modifier)) * rolled;
        std::int32_t signedProduct;
        std::memcpy(&signedProduct, &product, sizeof(signedProduct));
        const auto defaultValue = signedProduct / 100;

        runtime.resetRoomAbilityState();
        for (int slot = 0; slot < 10; ++slot)
        {
            const auto ability = spell->abilityIds[slot];
            if (ability == 0)
            {
                continue;
            }
            const auto value =
                spell->abilityValues[slot] != 0 ? static_cast<std::int32_t>(spell->abilityValues[slot]) : defaultValue;
            if (runtime.roomAbilityDiagnostics(user) && ability < 0xbf)
            {
                runtime.traceRoomAbility(user, ability, value);
            }
            runtime.applyRoomSpellAbility(user, *player, *spell, slot, value);
            // TODO: fix (native behavior): the DLL trusts this cache reload and
            // dereferences the result on the next occupied slot without checking
            // for a missing spell record.
            spell = runtime.get_spell_data(spellNumber);
        }

        if (runtime.pendingDestinationRoom() == 0 || runtime.pendingDestinationMap() == 0 ||
            !runtime.destinationMapAvailable(runtime.pendingDestinationMap()))
        {
            return;
        }
        player->draggedUser = -1;
        runtime.stopFollowers(user);
        // Destination globals are read after stop_following at 00475921.
        const auto destinationMap = runtime.pendingDestinationMap();
        const auto destinationRoom = runtime.pendingDestinationRoom();
        runtime.setPlayerRoom(user, destinationRoom, destinationMap, false);
    }

    // 00475949. Room-origin monster spells use a shared "ability applied" byte
    // across the ten ability slots. Ordinary duration abilities copy the spell to
    // every empty monster slot, matching the two complete native five-slot scans.
    std::int32_t RoomMonsterCastRuntime::monsterAbilityValue(std::uint32_t ability, const MonsterRecord &monster,
                                                             const KnownMonsterRecord *known)
    {
        return get_monster_ability_value(ability, 0, &monster, known, *this, *this, *this);
    }

    bool RoomMonsterCastRuntime::monsterHasAbility(std::uint32_t ability, const MonsterRecord &monster,
                                                   const KnownMonsterRecord *known)
    {
        return monster_has_ability(ability, 0, monster, known, *this, *this, *this);
    }

    int RoomMonsterCastRuntime::addCastSpellToMonster(std::uint32_t monsterNumber, std::uint32_t spellNumber,
                                                      std::int32_t rounds, std::int32_t value, const SpellRecord *spell)
    {
        return add_cast_spell_to_monster(monsterNumber, spellNumber, rounds, value, spell, 0, nullptr, *this, *this);
    }

    void room_cast_on_monster(std::uint32_t monsterNumber, std::uint16_t spellNumber, RoomMonsterCastRuntime &runtime)
    {
        const auto *spell = runtime.get_spell_data(spellNumber);
        auto *monster = const_cast<MonsterRecord *>(runtime.get_monster_data(monsterNumber));
        if (!spell || !monster)
        {
            return;
        }
        const auto *known = runtime.get_known_monster_data(monster->templateId);
        if (!known)
        {
            return;
        }

        const auto abilityValue = [&](std::uint32_t ability)
        { return runtime.monsterAbilityValue(ability, *monster, known); };
        const auto hasAbility = [&](std::uint32_t ability)
        { return runtime.monsterHasAbility(ability, *monster, known); };

        std::int32_t charmResistance = 0;
        for (const auto ability : spell->abilityIds)
        {
            switch (ability)
            {
            case 6:
                charmResistance = known->charmResistanceAt1A0;
                break;
            case 23:
                if (known->undeadAtAD == 0)
                {
                    return;
                }
                break;
            case 80:
                if (!hasAbility(78))
                {
                    return;
                }
                break;
            case 108:
                if (hasAbility(109))
                {
                    return;
                }
                break;
            default:
                break;
            }
        }

        // 00475a14 saves the level word before the ability helper can reload data.
        const auto requiredLevel = spell->requiredLevel;
        if (abilityValue(139) > static_cast<std::int32_t>(requiredLevel))
        {
            return;
        }

        std::optional<std::int32_t> resistance;
        // MOVSX/SUB/JB selects precisely 0..2; negative type words do not enter.
        if (static_cast<std::uint16_t>(spell->typeAtC4) < 3)
        {
            switch (spell->modifierTypeAtD0)
            {
            case 0:
                resistance = abilityValue(3);
                break;
            case 1:
                resistance = abilityValue(5);
                break;
            case 2:
                resistance = abilityValue(0x41);
                break;
            case 3:
                resistance = abilityValue(0x42);
                break;
            case 5:
                resistance = abilityValue(0x93);
                break;
            case 6:
                resistance = abilityValue(0x15);
                break;
            default:
                break;
            }
        }

        // The presence helper runs for every non-2 type; type 1 is read afterward.
        if (static_cast<std::uint8_t>(spell->resistanceTypeAtC6) == 2 ||
            (hasAbility(0x33) && static_cast<std::uint8_t>(spell->resistanceTypeAtC6) == 1))
        {
            const auto chance = std::min<std::int32_t>(charmResistance / 2, 98);
            if (runtime.genrdn(1, 100) <= chance)
            {
                return;
            }
        }

        auto minimum = static_cast<std::int32_t>(spell->minimumValueAtC0);
        const auto maximum = static_cast<std::int32_t>(spell->maximumValueAtC2);
        if (maximum < minimum)
        {
            minimum = maximum;
        }
        const auto roll = add32(runtime.genrdn(0, maximum - minimum + 1), minimum);
        // Resolve the unwritten slot at its actual read, after the saving/value RNG.
        // No adapter default invents zero or changes earlier gate/callback effects.
        if (!resistance)
        {
            resistance = runtime.roomMonsterEntryResistance();
        }
        if (!resistance)
        {
            throw RoomMonsterCastFrameUnavailable();
        }
        const auto product =
            signed32(static_cast<std::uint32_t>(subtract32(100, *resistance)) * static_cast<std::uint32_t>(roll));
        std::int32_t defaultValue = product / 100;
        if (defaultValue > spell->maximumValueAtC2)
        {
            defaultValue = spell->maximumValueAtC2;
        }

        const auto markApplied = [&] { runtime.setRoomMonsterAbilityApplied(true); };
        const auto validTargetType = [&]
        { return spell->targetTypeAtCC == 4 || spell->targetTypeAtCC == 6 || spell->targetTypeAtCC == 8; };
        const auto subtractHealth = [&](std::int32_t value)
        { monster->currentHealthAt18 = subtract16(monster->currentHealthAt18, value); };
        const auto checkDeath = [&]
        {
            if (!runtime.checkKillMonster(*monster, 0))
            {
                return false;
            }
            runtime.killAutocombatAgainstMonster(monsterNumber);
            return true;
        };
        const auto addToEveryMonsterSlot = [&](std::int32_t value, int &abilitySlot)
        {
            if (!validTargetType() || runtime.roomMonsterAbilityApplied())
            {
                return;
            }
            for (int slot = 0; slot < 5; ++slot)
            {
                if (monster->activeSpells[slot] != spell->number)
                {
                    continue;
                }
                monster->activeSpellRounds[slot] = spell->durationAtCE;
                monster->activeSpellValues[slot] = static_cast<std::int16_t>(value);
                monster->dirty = 1;
            }
            for (int slot = 0; slot < 5; ++slot)
            {
                if (monster->activeSpells[slot] != 0)
                {
                    continue;
                }
                monster->activeSpells[slot] = spell->number;
                monster->activeSpellRounds[slot] = spell->durationAtCE;
                monster->activeSpellValues[slot] = static_cast<std::int16_t>(value);
                monster->dirty = 1;
            }
            // Both five-slot loops reuse EBX, the outer ability index. Even if
            // neither changes a slot, the outer INC resumes at ability index six.
            abilitySlot = 5;
            markApplied();
        };

        bool killed = false;
        for (int slot = 0; slot < 10 && !killed; ++slot)
        {
            std::int32_t value =
                spell->abilityValues[slot] != 0 ? static_cast<std::int32_t>(spell->abilityValues[slot]) : defaultValue;
            if (value > spell->maximumValueAtC2)
            {
                value = spell->maximumValueAtC2;
            }

            switch (spell->abilityIds[slot])
            {
            case 0:
            case 13:
            case 14:
            case 15:
            case 16:
            case 23:
            case 26:
            case 52:
            case 53:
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
            case 148:
            case 150:
            case 153:
                break;

            case 1:
                if (!validTargetType())
                {
                    break;
                }
                monster->dirty = 1;
                subtractHealth(value);
                killed = checkDeath();
                markApplied();
                break;

            case 11:
                if (!validTargetType())
                {
                    break;
                }
                if (spell->durationAtCE == 0)
                {
                    monster->dirty = 1;
                    monster->energyAt16 =
                        static_cast<std::uint16_t>(monster->energyAt16 + static_cast<std::uint16_t>(value));
                }
                markApplied();
                break;

            case 12:
            case 20:
                if (validTargetType() && !runtime.roomMonsterAbilityApplied())
                {
                    markApplied();
                }
                break;

            case 17:
            {
                if (!validTargetType())
                {
                    break;
                }
                const auto factor = std::max<std::int32_t>(150 - charmResistance, 25);
                value = signed32(static_cast<std::uint32_t>(value) * static_cast<std::uint32_t>(factor)) / 100;
                if (value > spell->maximumValueAtC2)
                {
                    value = spell->maximumValueAtC2;
                }
                monster->dirty = 1;
                subtractHealth(value);
                killed = checkDeath();
                markApplied();
                break;
            }

            case 19:
                if (!validTargetType() || hasAbility(0x15))
                {
                    break;
                }
                monster->dirty = 1;
                if (monster->slowDrainAt14 < value)
                {
                    monster->slowDrainAt14 = static_cast<std::int16_t>(value);
                }
                if (spell->durationAtCE != 0)
                {
                    subtractHealth(value);
                }
                if (!runtime.roomMonsterAbilityApplied())
                {
                    runtime.addCastSpellToMonster(monsterNumber, spell->number, spell->durationAtCE, value, spell);
                }
                markApplied();
                break;

            case 95:
            {
                if (!validTargetType())
                {
                    break;
                }
                monster->dirty = 1;
                const auto lethal = static_cast<std::int32_t>(monster->currentHealthAt18) + 2;
                subtractHealth(lethal);
                killed = checkDeath();
                markApplied();
                break;
            }

            case 18:
            default:
                addToEveryMonsterSlot(value, slot);
                break;
            }
        }
    }

    // 0044a45d.
    void perform_spell_termination_monster_upkeep(MonsterRecord *monster, const SpellRecord *spell,
                                                  std::int16_t defaultValue)
    {
        if (!monster || !spell)
        {
            return;
        }
        for (int slot = 0; slot < 10; ++slot)
        {
            const auto value = spell->abilityValues[slot] != 0 ? spell->abilityValues[slot] : defaultValue;
            switch (spell->abilityIds[slot])
            {
            case 6: // Enslave Creature
                monster->dirty = 1;
                monster->ownerName[0] = '\0';
                monster->attackBlockAt116 = 0;
                monster->flagsAt128 &= ~std::uint32_t{1};
                break;
            case 19:
            { // Poison
                monster->dirty = 1;
                const auto wrapped = static_cast<std::uint16_t>(static_cast<std::uint16_t>(monster->slowDrainAt14) -
                                                                static_cast<std::uint16_t>(value));
                monster->slowDrainAt14 = static_cast<std::int16_t>(wrapped);
                if (monster->slowDrainAt14 < 0)
                {
                    monster->slowDrainAt14 = 0;
                }
                break;
            }
            default:
                break;
            }
        }
    }

    // 00449bf0. Processes the ten ability/value pairs for one player spell tick.
    void perform_routine_spell_player_upkeep(int user, PlayerRecord *player, const SpellRecord *spell,
                                             std::int32_t defaultValue, SpellUpkeepRuntime &runtime)
    {
        if (!player || !spell)
        {
            return;
        }
        for (int slot = 0; slot < 10; ++slot)
        {
            const auto value = upkeepValue(*spell, slot, defaultValue);
            const auto shortValue = static_cast<std::int16_t>(value);
            switch (spell->abilityIds[slot])
            {
            case 1:
            case 8:
            {
                player->healthAtB0 = subtract16(player->healthAtB0, shortValue);
                runtime.prfPrompt(user);
                runtime.tellUser(user);
                if (player->healthAtB0 < 1 && add32(value, player->healthAtB0) > 0)
                {
                    runtime.knockPlayerDown(*player);
                }
                break;
            }
            case 11:
                player->energyAtBA =
                    static_cast<std::uint16_t>(player->energyAtBA + static_cast<std::uint16_t>(shortValue));
                if (player->energyAtBA > player->energyAtB8)
                {
                    player->energyAtBA = player->energyAtB8;
                }
                break;
            case 15:
                player->spellCounterAtCE = add16(player->spellCounterAtCE, shortValue);
                break;
            case 16:
                player->spellCounterAtD0 = add16(player->spellCounterAtD0, shortValue);
                break;
            case 18:
                player->healthAtB0 = add16(player->healthAtB0, shortValue);
                if (player->healthAtB0 > static_cast<std::int16_t>(player->maximumHitPoints))
                {
                    player->healthAtB0 = static_cast<std::int16_t>(player->maximumHitPoints);
                }
                runtime.prfPrompt(user);
                runtime.tellUser(user);
                break;
            case 20:
                if (subtract32(player->spellStateAtBE, value) < player->spellStateAtBE)
                {
                    player->spellStateAtBE = subtract16(player->spellStateAtBE, shortValue);
                }
                if (player->spellStateAtBE < 0)
                {
                    player->spellStateAtBE = 0;
                }
                break;
            case 60:
                if (runtime.genrdn(0, 100) < value)
                {
                    const auto direction = runtime.pickValidRandomDirection(player->mapNumber, player->roomNumber);
                    if (direction != -1)
                    {
                        runtime.moveUser(user, static_cast<std::uint32_t>(direction), 6);
                    }
                }
                break;
            case 150:
                player->currentMana = add16(player->currentMana, shortValue);
                if (player->currentMana < 0)
                {
                    player->currentMana = 0;
                }
                // 00449ec1: MOVSX current mana, MOVZX maximum mana.
                if (player->currentMana > static_cast<std::int32_t>(player->maximumMana))
                {
                    player->currentMana = static_cast<std::int16_t>(player->maximumMana);
                }
                runtime.prfPrompt(user);
                runtime.tellUser(user);
                break;
            default:
                break;
            }
        }
    }

    // 00449f4d. Reverses persistent stat abilities and optionally chains a new
    // no-target spell through abilities 151 (spell ID) and 164 (chance).
    void perform_spell_termination_player_upkeep(int user, PlayerRecord *player, const SpellRecord *spell,
                                                 std::int32_t defaultValue, bool expired, SpellUpkeepRuntime &runtime)
    {
        if (!player || !spell)
        {
            return;
        }
        // 00449f4d appends this prefix even when there is no termination message.
        runtime.appendSpellTerminationText("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                           "\x1b[[\x1b[0;33m| \b \b \b \b]");
        const auto message = firstAbilityValue(*spell, 0x73);
        if (message != 0)
        {
            runtime.displaySpellTermination(user, *spell, message);
        }

        std::uint16_t chainedSpell = 0;
        std::int32_t chance = 100;
        for (int slot = 0; slot < 10; ++slot)
        {
            const auto value = upkeepValue(*spell, slot, defaultValue);
            const auto word = static_cast<std::uint16_t>(value);
            const auto signedValue = static_cast<std::int16_t>(value);
            switch (spell->abilityIds[slot])
            {
            case 19:
                player->spellStateAtBE = subtract16(player->spellStateAtBE, signedValue);
                if (player->spellStateAtBE < 0)
                {
                    player->spellStateAtBE = 0;
                }
                break;
            case 44:
                player->effectiveIntellect -= word;
                break;
            case 45:
                player->effectiveWillpower -= word;
                break;
            case 46:
                player->effectiveStrength -= word;
                break;
            case 47:
                player->effectiveHealth -= word;
                break;
            case 48:
                player->effectiveAgility -= word;
                break;
            case 49:
                player->effectiveCharm -= word;
                break;
            case 88:
                player->maximumHitPoints -= word;
                player->healthAtB0 = subtract16(player->healthAtB0, signedValue);
                break;
            case 151:
                chainedSpell = word;
                break;
            case 160:
                // 0044a161 passes EAX intact; the purge helper compares full DWORDs.
                purge_spell_from_spellbook(*player, static_cast<std::uint32_t>(value));
                break;
            case 164:
                chance = value;
                break;
            default:
                break;
            }
        }
        if (expired && chainedSpell != 0 && runtime.genrdn(0, 100) < chance)
        {
            runtime.castNoTargetSpellCopy(chainedSpell, user, 2);
        }
        runtime.calculateSecondaryStats(user, 2);
    }

    // 0044a263. Monster ticks share the damage, energy, healing, poison, and random
    // movement abilities with players, while marking mutations through dirty.
    void perform_routine_spell_monster_upkeep(MonsterRecord *monster, const SpellRecord *spell,
                                              std::int32_t defaultValue, SpellUpkeepRuntime &runtime)
    {
        if (!monster || !spell)
        {
            return;
        }
        for (int slot = 0; slot < 10; ++slot)
        {
            const auto value = upkeepValue(*spell, slot, defaultValue);
            const auto shortValue = static_cast<std::int16_t>(value);
            switch (spell->abilityIds[slot])
            {
            case 1:
                monster->dirty = 1;
                monster->currentHealthAt18 = subtract16(monster->currentHealthAt18, shortValue);
                break;
            case 11:
                monster->energyAt16 =
                    static_cast<std::uint16_t>(monster->energyAt16 + static_cast<std::uint16_t>(shortValue));
                if (monster->energyAt16 > monster->energyAt114)
                {
                    monster->energyAt16 = monster->energyAt114;
                }
                break;
            case 18:
                monster->dirty = 1;
                monster->currentHealthAt18 = add16(monster->currentHealthAt18, shortValue);
                break;
            case 20:
                if (subtract32(monster->slowDrainAt14, value) < monster->slowDrainAt14)
                {
                    monster->dirty = 1;
                    monster->slowDrainAt14 = subtract16(monster->slowDrainAt14, shortValue);
                    if (monster->slowDrainAt14 < 0)
                    {
                        monster->slowDrainAt14 = 0;
                    }
                }
                break;
            case 60:
                if (runtime.genrdn(0, 100) < value)
                {
                    const auto direction = runtime.pickValidRandomDirection(monster->mapNumber, monster->roomNumber);
                    if (direction != -1)
                    {
                        runtime.moveMonster(monster->number, direction, -1, false);
                    }
                }
                break;
            default:
                break;
            }
        }
    }

    // 0044b180.
    std::uint32_t use_item_target(const ItemRecord *sourceItem, int user, std::uint32_t targetItem, ItemRecords &items,
                                  UseItemTargetRuntime &runtime)
    {
        // The DLL looks up the target item before it tests the source pointer.
        const auto *target = items.get_item_data(targetItem);
        if (!sourceItem || !target)
        {
            return 0;
        }
        std::uint32_t result = 0;
        for (int slot = 0; slot < 20; ++slot)
        {
            if (sourceItem->abilityIds[slot] != 43)
            {
                continue;
            }
            auto *spell = runtime.allocateSpell(sourceItem->abilityValues[slot]);
            if (!spell)
            {
                continue;
            }
            const auto *player = runtime.get_player(user);
            if (!player || !runtime.userCanUseSpell(*player, *spell))
            {
                runtime.clrprf();
            }
            else
            {
                result = runtime.castItemTarget(*spell, user, targetItem, true);
            }
            runtime.freeSpell(spell);
        }
        return result;
    }

    // 0044af2e. Ability 114 is the conditional gate used by action type 11;
    // ability 43 casts the spell number stored in the parallel value slot.
    bool use_monster_target(const ItemRecord *sourceItem, int user, std::uint32_t monsterNumber,
                            std::int32_t actionType, UseMonsterTargetRuntime &runtime)
    {
        // The DLL looks the monster up before it tests the item pointer.
        const bool monsterPresent = runtime.get_monster_data(monsterNumber) != nullptr;
        if (!monsterPresent || !sourceItem)
        {
            return false;
        }

        bool result = false;
        bool chancePassed = false;
        bool finished = false;
        for (std::size_t slot = 0; slot < 20 && !finished; ++slot)
        {
            const auto ability = sourceItem->abilityIds[slot];
            if (ability == 0)
            {
                continue;
            }

            if (runtime.diagnosticsEnabled(user))
            {
                runtime.append("DBG: Ability: " + std::to_string(ability) + " (" + (chancePassed ? "FAA" : "") + "," +
                               (finished ? "finished" : "") + ")\r");
                runtime.tell_user(user);
            }

            const auto value = sourceItem->abilityValues[slot];
            if (ability == 43)
            {
                if (actionType == 11 && !chancePassed)
                {
                    continue;
                }
                auto *spell = runtime.allocateSpell(value);
                if (spell && spell->number != 0)
                {
                    auto *player = runtime.get_player(user);
                    if (player && runtime.userCanUseSpell(*player, *spell))
                    {
                        if (runtime.diagnosticsEnabled(user))
                        {
                            runtime.append("DEBUG : CASTING " + std::to_string(spell->number) + ".\r");
                            runtime.tell_user(user);
                        }
                        result = runtime.castMonsterTarget(*spell, user, monsterNumber, true);
                        if (!result && runtime.diagnosticsEnabled(user))
                        {
                            runtime.append("DEBUG : SPELL FAILED\r");
                            runtime.tell_user(user);
                        }
                    }
                    else if (runtime.diagnosticsEnabled(user))
                    {
                        runtime.append("You cannot use spell " + std::to_string(spell->number) + ".\r");
                        runtime.tell_user(user);
                    }
                }
                runtime.freeSpell(spell);
            }
            else if (ability == 114)
            {
                if (value == 0 || runtime.genrdn(0, 100) < value)
                {
                    chancePassed = true;
                }
                if (actionType != 11)
                {
                    finished = true;
                }
            }
            else if ((actionType != 11 || chancePassed) && runtime.diagnosticsEnabled(user))
            {
                runtime.append("USE MONSTER TARGET DEFAULT.\r");
                runtime.tell_user(user);
            }
        }
        return result;
    }

    // 0044ac25. Direct stat abilities and spell casting share ability 114's
    // conditional gate when invoked as action type 11.
    std::uint8_t use_player_target(const ItemRecord *sourceItem, int user, int targetUser, std::int32_t actionType,
                                   UsePlayerTargetRuntime &runtime)
    {
        auto *target = runtime.get_player(targetUser);
        auto *sourcePlayer = runtime.get_player(user);
        if (!sourceItem || !target)
        {
            return false;
        }

        if (runtime.diagnosticsEnabled(user))
        {
            runtime.append("DBG: Using\r");
            runtime.tell_user(user);
        }

        // Native AL is retained verbatim: status 2 stops a lethal melee proc.
        std::uint8_t result = 0;
        bool chancePassed = false;
        bool finished = false;
        for (std::size_t slot = 0; slot < 20 && !finished; ++slot)
        {
            const auto ability = sourceItem->abilityIds[slot];
            const auto value = sourceItem->abilityValues[slot];
            const bool allowed = actionType != 11 || chancePassed;
            switch (ability)
            {
            case 18:
                if (!allowed)
                {
                    break;
                }
                target->healthAtB0 = static_cast<std::int16_t>(target->healthAtB0 + value);
                if (target->healthAtB0 > static_cast<std::int16_t>(target->maximumHitPoints))
                {
                    target->healthAtB0 = static_cast<std::int16_t>(target->maximumHitPoints);
                }
                runtime.append("You receive " + std::to_string(value) + " hit points.\r");
                runtime.prfPrompt(targetUser);
                runtime.tell_user(targetUser);
                result = true;
                break;
            case 43:
            {
                if (!allowed)
                {
                    break;
                }
                if (runtime.diagnosticsEnabled(user))
                {
                    runtime.append("DBG: About to check to cast\r");
                    runtime.tell_user(user);
                }
                auto *spell = runtime.allocateSpell(value);
                if (spell)
                {
                    const bool usable = spell->requiredMagicType == 0 ||
                                        (sourcePlayer && runtime.userCanUseSpell(*sourcePlayer, *spell));
                    if (usable)
                    {
                        if (runtime.diagnosticsEnabled(user))
                        {
                            runtime.append("DBG: About to cast " + std::string(spell->name) + "\r");
                            runtime.tell_user(user);
                        }
                        result = runtime.castUserTarget(*spell, user, targetUser, true, true);
                    }
                    else
                    {
                        runtime.clrprf();
                    }
                    // A failed allocation is not freed here (unlike use_monster_target).
                    runtime.freeSpell(spell);
                }
                break;
            }
            case 54:
                if (allowed)
                {
                    target->lightAtCC = static_cast<std::int16_t>(target->lightAtCC + value);
                    result = true;
                }
                break;
            case 55:
                if (allowed)
                {
                    target->itemEffectValueAt6B8 = static_cast<std::int16_t>(target->itemEffectValueAt6B8 + value);
                    result = true;
                }
                break;
            case 114:
                if (value == 0 || runtime.genrdn(0, 100) < value)
                {
                    chancePassed = true;
                }
                if (actionType != 11)
                {
                    finished = true;
                }
                break;
            case 150:
                if (!allowed)
                {
                    break;
                }
                target->currentMana = static_cast<std::int16_t>(target->currentMana + value);
                if (target->currentMana < 0)
                {
                    target->currentMana = 0;
                }
                if (target->currentMana > static_cast<std::int32_t>(target->maximumMana))
                {
                    target->currentMana = static_cast<std::int16_t>(target->maximumMana);
                }
                runtime.append("You receive " + std::to_string(value) + " mana.\r");
                runtime.prfPrompt(targetUser);
                runtime.tell_user(targetUser);
                result = true;
                break;
            default:
                break;
            }
        }
        return result;
    }

} // namespace wccmmud
