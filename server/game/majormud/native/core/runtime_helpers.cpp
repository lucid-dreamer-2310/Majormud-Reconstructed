#include "runtime_helpers.hpp"

#include "character_methods.hpp"
#include "equipment_methods.hpp"
#include "player_methods.hpp"
#include "utility_methods.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>
#include <string>
#include <string_view>

namespace wccmmud
{

    // 00404f93. The DLL checks four dedicated recycle slots before allocating a
    // fresh zeroed 256-byte buffer.
    FixedBuffer256 *acquire_fixed_buffer_256(FixedBufferPool256 &pool)
    {
        for (auto &slot : pool.slots)
        {
            if (slot)
            {
                return slot.release();
            }
        }
        return new (std::nothrow) FixedBuffer256{};
    }

    // 00404fff. A full pool frees its OLD fourth entry before storing the incoming
    // buffer there. The native argument is a pointer value, not a pointer reference.
    void release_fixed_buffer_256(FixedBuffer256 *buffer, FixedBufferPool256 &pool)
    {
        for (auto &slot : pool.slots)
        {
            if (!slot)
            {
                slot.reset(buffer);
                return;
            }
        }
        // Keep the old pointer visible in this slot during deallocation, matching
        // galfree(oldFourth) before the native replacement store. Release the stale
        // ownership immediately afterward so reset cannot delete it a second time.
        delete pool.slots.back().get();
        (void)pool.slots.back().release();
        pool.slots.back().reset(buffer);
    }

    // 00476b4e: the returned pointer aliases the DLL-style shared line buffer.
    const char *MudIniReader::read(const char *key, TextPrimitives &text)
    {
        auto *file = std::fopen("wccmmud.ini", "rt");
        if (!file)
        {
            return nullptr;
        }

        while (std::fgets(line_.data(), static_cast<int>(line_.size()), file))
        {
            line_.back() = '\0';
            if (text.sameto(key, line_.data()) == 0)
            {
                continue;
            }

            auto *value = std::strchr(line_.data(), '=');
            if (value)
            {
                ++value;
                // Keep scanning after either delimiter as the DLL does; normally
                // CR and LF are adjacent at the end of the input line.
                for (auto *cursor = value; cursor < line_.data() + line_.size() && *cursor != '\0'; ++cursor)
                {
                    if (*cursor == '\r' || *cursor == '\n')
                    {
                        *cursor = '\0';
                    }
                }
            }
            std::fclose(file);
            return value;
        }

        std::fclose(file);
        return nullptr;
    }

    const char *read_mud_ini_value(const char *key, MudIniReader &reader, TextPrimitives &text)
    {
        return reader.read(key, text);
    }

    // 00473f9c: the public method is only a forwarding wrapper.
    const char *get_mud_ini_value(const char *key, MudIniReader &reader, TextPrimitives &text)
    {
        return read_mud_ini_value(key, reader, text);
    }

    // 00472c02. The state values are the native parser's zero/default state, a
    // pending '%', a pending "%f", and a pending "%b", respectively.
    std::string substitute_string(const char *source, const PlayerRecord &player, int user, const char *extra,
                                  PlayerRecords &players, RaceRecords &races, ClassRecords &classes,
                                  CurrencyRates rates, ExperienceTrace *experienceTrace)
    {
        static constexpr std::array<std::string_view, 4> primaryColour{
            "\x1b[[\x1b[0;37m| \b \b \b \b]", "\x1b[[\x1b[0;37m| \b \b \b \b]", "\x1b[[\x1b[0;36m| \b \b \b \b]",
            "\x1b[[\x1b[0;36m| \b \b \b \b]"};
        static constexpr std::array<std::string_view, 8> foreground{"\x1b[30m", "\x1b[31m", "\x1b[32m", "\x1b[33m",
                                                                    "\x1b[34m", "\x1b[35m", "\x1b[36m", "\x1b[37m"};
        // Index two really repeats green (42), rather than using yellow (43).
        static constexpr std::array<std::string_view, 8> background{"\x1b[40m", "\x1b[42m", "\x1b[42m", "\x1b[43m",
                                                                    "\x1b[44m", "\x1b[45m", "\x1b[46m", "\x1b[47m"};

        std::string result;
        result.reserve(220);
        int state = 0;
        int outputBytes = 0;
        bool colourizedHealth = false;

        const auto appendExpansion = [&](std::string_view expansion)
        {
            result.append(expansion);
            outputBytes += static_cast<int>(expansion.size());
            state = 0;
        };
        const auto appendNumber = [&](auto value)
        {
            const auto text = std::to_string(value);
            appendExpansion(text);
        };
        const auto appendLiteral = [&](char current)
        {
            if (state == 1)
            {
                result.push_back('%');
            }
            else if (state == 2)
            {
                result.append("%f");
            }
            else if (state == 3)
            {
                result.append("%b");
            }
            result.push_back(current);
            ++outputBytes;
            state = 0;
        };

        for (const char *cursor = source; *cursor != '\0' && outputBytes < 0xc4; ++cursor)
        {
            const char current = *cursor;
            if (current == '%')
            {
                if (state == 0)
                {
                    state = 1;
                }
                else
                {
                    appendExpansion("%%");
                }
                continue;
            }
            if (current == 'f' && state == 1)
            {
                state = 2;
                continue;
            }
            if (current == 'b' && state == 1)
            {
                state = 3;
                continue;
            }
            if (current >= '0' && current <= '7')
            {
                if (state == 2 || state == 3)
                {
                    colourizedHealth = false;
                    const auto index = static_cast<std::size_t>(current - '0');
                    appendExpansion(state == 2 ? foreground[index] : background[index]);
                }
                else
                {
                    // The digit jump-table bypasses the pending-'%' prefix path.
                    result.push_back(current);
                    ++outputBytes;
                    state = 0;
                }
                continue;
            }
            if (state != 1)
            {
                appendLiteral(current);
                continue;
            }

            switch (current)
            {
            case 'B':
                appendExpansion("\x1b[1m");
                break;
            case 'N':
                appendExpansion("\x1b[0m");
                break;
            case 'U':
                appendExpansion("\x1b[4m");
                break;
            case 'L':
                appendExpansion("\x1b[5m");
                break;
            case 'R':
                appendExpansion("\x1b[7m");
                break;
            case 'H':
                appendNumber(static_cast<std::int16_t>(player.maximumHitPoints));
                break;
            case 'M':
                appendNumber(player.maximumMana);
                break;
            case 'm':
                appendNumber(player.currentMana);
                break;
            case 'c':
                appendNumber(get_user_currency(user, players, rates));
                break;
            case 'P':
                appendExpansion(object_pronoun(user, players));
                break;
            case 'p':
                appendExpansion(possessive_pronoun(user, players));
                break;
            case 'i':
                appendExpansion(player.name);
                break;
            case 't':
                appendExpansion(extra ? extra : "nothing");
                break;
            case 'n':
                appendExpansion("\r");
                break;
            case 'd':
            {
                colourizedHealth = true;
                // Native code directly indexes the four-pointer table. Valid
                // player records use colour modes zero through three.
                appendExpansion(primaryColour.at(player.colourModeAt7D0));
                break;
            }
            case 'h':
            {
                if (!colourizedHealth)
                {
                    appendNumber(player.healthAtB0);
                    break;
                }
                std::string health;
                health.append(get_hp_colour(player.healthAtB0, static_cast<std::int16_t>(player.maximumHitPoints),
                                            player.colourModeAt7D0));
                health.append(std::to_string(player.healthAtB0));
                health.append(primaryColour.at(player.colourModeAt7D0));
                appendExpansion(health);
                break;
            }
            case 'r':
                if ((player.flagsAt6F4 & 0x0400u) != 0)
                {
                    appendExpansion(" (Resting) ");
                }
                else if ((player.flagsAt7C8 & 0x0100u) != 0)
                {
                    appendExpansion(" (Meditating) ");
                }
                else
                {
                    state = 0;
                }
                break;
            case 'w':
                appendExpansion((player.flagsAt700 & 0x0010u) != 0 ? "On" : "Off");
                break;
            case 'x':
                appendNumber(player.legacyExperience);
                break;
            case 'X':
            {
                // Both lookups occur before either result is checked in the DLL.
                const auto *race = races.get_race_data(player.raceId);
                const auto *profession = classes.get_class_data(player.classId);
                if (!race || !profession)
                {
                    // This failure path resets the parser state before falling
                    // through, so it emits just 'X' and drops the pending '%'.
                    state = 0;
                    appendLiteral('X');
                    break;
                }
                auto remaining = calc_exp_needed(player.level,
                                                 static_cast<std::int32_t>(race->experienceModifierAt62) +
                                                     static_cast<std::int32_t>(profession->experienceModifierAt24),
                                                 experienceTrace);
                remaining -= player.legacyExperience;
                if (static_cast<std::int32_t>(remaining) < 0)
                {
                    remaining = 0;
                }
                appendNumber(remaining);
                break;
            }
            default:
                appendLiteral(current);
                break;
            }
        }
        return result;
    }

    // 004733ce.
    void prf_custom_statline(const char *source, const PlayerRecord &player, int user, StatlineOutput &output,
                             CurrencyRates rates)
    {
        output.append(substitute_string(source, player, user, nullptr, output, output, output, rates));
    }

    // 00433af0. These are the exact three-byte strings stored by the DLL.
    void prf_wait_cycle(WaitCycleState &state, BufferedGameOutput &output)
    {
        static constexpr const char *frames[] = {"\b-", "\b\\", "\b|", "\b/"};
        if (state.phase <= 3)
        {
            output.append(frames[state.phase]);
        }
        ++state.phase;
        if (state.phase > 3)
        {
            state.phase = 0;
        }
    }

    // 0046b132.
    void cleanup_data_for_cs(char *text)
    {
        auto *read = text;
        auto *write = text;
        while (*read != '\0')
        {
            if (*read == '\b')
            {
                ++read;
                if (write > text)
                {
                    --write;
                    *write = '\0';
                }
            }
            else if (*read == '\t')
            {
                ++read;
                *write++ = ' ';
            }
            else
            {
                *write++ = *read++;
            }
        }
        *write = '\0';
    }

    // 0043bab4.
    bool display_coin_description(int user, const char *query, CoinDescriptionOutput &output,
                                  const CurrencyNames &currencyNames)
    {
        // Original 00480248 is the shared plural table, including option 23h's
        // reloaded pointer target. It is not a second immutable name table.
        const char *names[] = {
            currencyNames.plural[0].c_str(),
            currencyNames.plural[1].c_str(),
            currencyNames.plural[2].c_str(),
            currencyNames.plural[3].c_str(),
            currencyNames.plural[4].c_str(),
            nullptr // Original table terminator at 0048025c.
        };
        static constexpr const char *descriptions[] = {
            "The copper farthings look like they've been around forever.", "The silver nobles glitter with use.",
            "The gold crowns are rustic and used.", "The platinum pieces shine as though they were new.", nullptr};

        const int match = output.matchString(query, names, false);
        if (match < 0 || match >= 5)
        {
            return false;
        }
        if (descriptions[match])
        {
            output.append(descriptions[match]);
        }
        else
        {
            output.append("The ");
            output.append(names[match]);
            output.append(" glitter like nothing you have ever seen before.");
        }
        output.append("\r");
        output.tell_user(user);
        return true;
    }

    // 004376b9. The configured denomination at index four is the singular target
    // of the first line. Passing -1 leaves the completed text in the shared buffer.
    void display_conversion_rates(int user, const CurrencyRates &rates, const CurrencyNames &names,
                                  BufferedGameOutput &output)
    {
        output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                      "\x1b[[\x1b[0;36m| \b \b \b \b]");
        output.append("\rThe currency conversion rates are:\r");

        const auto appendRate = [&](std::uint32_t amount, std::size_t pluralIndex, std::size_t singularIndex)
        {
            const std::string line = std::to_string(static_cast<std::int32_t>(amount)) + " " +
                                     names.plural.at(pluralIndex) + " == 1 " + names.singular.at(singularIndex) + "\r";
            output.append(line);
        };
        appendRate(rates.platinumPerRunic, 3, 4);
        appendRate(rates.goldPerPlatinum, 2, 3);
        appendRate(rates.silverPerGold, 1, 2);
        appendRate(rates.copperPerSilver, 0, 1);
        if (user != -1)
        {
            output.tell_user(user);
        }
    }

    // 0043cf35.
    bool display_protected_reason(const PlayerRecord *player, RoomRecords &rooms, LongTextOutput &output)
    {
        if (!player)
        {
            return false;
        }
        const auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->protectedReasonTextAt5F4 == 0)
        {
            return false;
        }
        output.displayLongText(room->protectedReasonTextAt5F4, "");
        return true;
    }

    // 00420f54. The escape sequence is copied byte-for-byte from 0047fbb0.
    void show_current_emulations(const EmulationState &state, GameSessions &sessions, PlayerRecords &players,
                                 BufferedGameOutput &output)
    {
        output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[1;34m"
                      "| \b \b \b \b]");
        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (static_cast<std::size_t>(user) >= state.users.size() ||
                state.users[static_cast<std::size_t>(user)] == 0)
            {
                continue;
            }
            const auto *name = get_player_name(user, players);
            output.append(std::to_string(user));
            output.append(" -- ");
            if (name)
            {
                output.append(name);
            }
            output.append("\r");
            output.tell_user(output.currentUser());
        }
    }

    // 00423dfd: each pass examines at most 300 slots and saves at most the
    // configured number of active game users. 00423e2b rereads option DWORD
    // 00482c90 after each callback; the caller must bind its live setting.
    void save_characters(CharacterSaveState &state, const std::int32_t &maximumSaves, CharacterSaveRuntime &runtime)
    {
        int examined = 0;
        int saved = 0;
        while (examined < 300 && saved < maximumSaves && state.cursor < runtime.terminalCount())
        {
            ++examined;
            if (is_active_game_user(state.cursor, runtime))
            {
                runtime.savePlayer(state.cursor);
                ++saved;
            }
            const auto cursorBits = static_cast<std::uint32_t>(state.cursor) + 1u;
            std::memcpy(&state.cursor, &cursorBits, sizeof state.cursor);
        }
        if (state.cursor >= runtime.terminalCount())
        {
            state.cursor = 0;
        }
    }

    // 0041e022: the comparison starts at player offset zero, the BBS account ID.
    int get_user_number_from_id(const char *accountName, GameSessions &sessions, PlayerRecords &players,
                                TextPrimitives &text)
    {
        if (!accountName)
        {
            return -1;
        }
        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, sessions))
            {
                continue;
            }
            const auto *player = players.get_player(user);
            if (player && text.sameas(accountName, player->bbsName) != 0)
            {
                return user;
            }
        }
        return -1;
    }

    // 0042a12e. Legal levels 2..5 form one side, 6..7 are neutral, and the
    // remaining values form the other side.
    std::uint8_t player_fighter_alignment_mode(const PlayerRecord &player)
    {
        const auto legal = static_cast<std::uint8_t>(get_legal_level(player.legalScore));
        if (legal >= 2 && legal <= 5)
        {
            return 2;
        }
        if (legal >= 6 && legal <= 7)
        {
            return 0;
        }
        return 1;
    }

    // 0042a15c.
    std::uint8_t monster_fighter_alignment_mode(const KnownMonsterRecord &monster)
    {
        switch (monster.alignmentAtAE)
        {
        case 0:
        case 4:
            return 0;
        case 1:
        case 2:
        case 6:
            return 2;
        default:
            return 1;
        }
    }

    // 0042a19d. Converts the current player state into the shared 0x24c-byte
    // combat representation. Arithmetic helpers below explicitly keep the x86
    // low dword where the native code discards IMUL's high result.
    bool move_player_to_fighter(PlayerRecord *player, FighterView *fighter, std::int8_t requestedMode,
                                const AttackCommandState &attackState, bool &weaponTooFast,
                                FighterConstructionRuntime &runtime)
    {
        const auto signed32 = [](std::uint32_t value)
        {
            return value <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())
                       ? static_cast<std::int32_t>(value)
                       : static_cast<std::int32_t>(static_cast<std::int64_t>(value) - 0x100000000LL);
        };
        const auto add32 = [&](std::int32_t left, std::int32_t right)
        { return signed32(static_cast<std::uint32_t>(left) + static_cast<std::uint32_t>(right)); };
        const auto sub32 = [&](std::int32_t left, std::int32_t right)
        { return signed32(static_cast<std::uint32_t>(left) - static_cast<std::uint32_t>(right)); };
        const auto mul32 = [&](std::int32_t left, std::int32_t right)
        { return signed32(static_cast<std::uint32_t>(left) * static_cast<std::uint32_t>(right)); };
        const auto signedLowProductDivide = [&](std::int32_t left, std::int32_t right, std::int32_t divisor)
        { return mul32(left, right) / divisor; };
        const auto unsignedLowProductDivide = [&](std::int32_t left, std::int32_t right, std::uint32_t divisor)
        {
            const auto low = static_cast<std::uint32_t>(left) * static_cast<std::uint32_t>(right);
            return signed32(low / divisor);
        };

        if (!player || !fighter)
        {
            return false;
        }

        fighter->attackRating = 0;
        fighter->defenseRating = 0;
        fighter->defenseBonus = 0;
        fighter->armor = 0;
        fighter->valueAt10 = 0;
        fighter->attackerModifierAt248 = 0;
        fighter->valueAt14 = 5;
        fighter->minimumDamage = 1;
        fighter->maximumDamage = 4;

        const auto ability =
            [&](std::uint32_t number, std::uint32_t secondary = 0, std::int32_t *secondaryValue = nullptr)
        { return runtime.get_user_ability_value(number, -1, player, secondary, secondaryValue); };
        if (static_cast<std::int8_t>(player_fighter_alignment_mode(*player)) != requestedMode)
        {
            if (requestedMode == 0)
            {
                fighter->defenseBonus = ability(0x19);
            }
            // Native mode zero falls through and overwrites ability 25 with 24.
            if (requestedMode == 0 || requestedMode == 2)
            {
                fighter->defenseBonus = ability(0x18);
            }
        }
        if (user_has_ability(9, -1, player, runtime, runtime, runtime, runtime, runtime))
        {
            fighter->defenseBonus = add32(fighter->defenseBonus, 10);
        }

        const auto martialBase = add32(static_cast<std::int32_t>(player->baseMartialArts),
                                       static_cast<std::int16_t>(player->martialArtsBonusAt7B4));
        fighter->criticalChance = martialBase < 1 ? 1 : martialBase;

        if (player->healthAtB0 < 1)
        {
            fighter->defensiveChanceAt20 = -1;
        }
        else
        {
            fighter->defensiveChanceAt20 = ability(0x22);
            fighter->defensiveChanceAt20 =
                add32(fighter->defensiveChanceAt20, (static_cast<std::int32_t>(player->effectiveCharm) - 50) / 5);
            fighter->defensiveChanceAt20 =
                add32(fighter->defensiveChanceAt20, static_cast<std::int32_t>(player->level) / 5);
            fighter->defensiveChanceAt20 =
                add32(fighter->defensiveChanceAt20, (static_cast<std::int32_t>(player->effectiveAgility) - 50) / 3);
        }

        const auto *profession = runtime.get_class_data(player->classId);
        if (!profession)
        {
            char message[96]{};
            std::snprintf(message, sizeof message, "Class %u does not exist in moveplayertofighter",
                          static_cast<unsigned>(player->classId));
            runtime.internalError(message, -1);
            return false;
        }

        ComponentStringState componentState{};
        auto &messages = fighter->detailsAt28.messages;
        std::uint8_t selected = 0;
        const auto selectThree = [&](const char *first, const char *second, const char *third, char *firstDestination,
                                     char *secondDestination, char *thirdDestination)
        {
            std::strcpy(firstDestination, get_component_string(first, 0, &selected, componentState, runtime));
            std::strcpy(secondDestination, get_component_string(second, selected, nullptr, componentState, runtime));
            std::strcpy(thirdDestination, get_component_string(third, selected, nullptr, componentState, runtime));
        };
        const auto selectHit = [&](const char *first, const char *second, const char *third)
        { selectThree(first, second, third, messages.hitToAttacker, messages.hitToDefender, messages.hitToRoom); };
        const auto selectMiss = [&](const char *first, const char *second, const char *third)
        { selectThree(first, second, third, messages.missToAttacker, messages.missToDefender, messages.missToRoom); };
        const auto copyHitMessage = [&](MessageRecord &message)
        { selectHit(message.line1, message.line2, message.line3); };
        const auto copyMissMessage = [&](MessageRecord &message)
        { selectMiss(message.line1, message.line2, message.line3); };
        const auto computeEnergy = [&](std::int32_t numerator, std::int32_t addition)
        {
            return compute_energy_used(player->energyAtB8, profession->combatAt48, player->level, numerator,
                                       player->effectiveAgility, addition, runtime);
        };
        const auto unarmedEnergy = [&] { return computeEnergy((player->flagsAt7C8 & 2u) != 0 ? 0x708 : 0x4b0, 0); };
        const auto configureFists = [&]
        {
            fighter->valueAt14 = unarmedEnergy();
            std::strcpy(messages.weaponName, "fists");
            selectHit("punch", "punches", "punches");
        };
        const auto configureMartialDamage = [&](std::int32_t abilityValue, std::int32_t maximumOffset)
        {
            const auto level = std::min<std::int32_t>(player->level, 20);
            fighter->minimumDamage = add32(mul32(level, abilityValue) / 8, 2);
            const auto maximumNumerator =
                maximumOffset == 6 ? mul32(level + 3, abilityValue) : mul32(level, abilityValue);
            const auto divisor = maximumOffset == 6 ? 4 : 6;
            fighter->maximumDamage = add32(maximumNumerator / divisor, maximumOffset);
        };

        std::uint32_t armourTotal = 0;
        std::int32_t accuracy = 0;
        bool strengthPenalty = false;
        bool armourTypesThreeToSix = false;
        bool armourTypeSeven = false;
        bool armourTypeEight = false;
        bool armourTypeNine = false;
        MessageRecord *hitMessage = nullptr;
        MessageRecord *missMessage = nullptr;

        switch (attackState.attackTypeAt4877E4)
        {
        case 1:
        {
            fighter->valueAt14 = computeEnergy((player->flagsAt7C8 & 2u) != 0 ? 0x6d6 : 0x47e, 0);
            std::strcpy(messages.weaponName, "fists of fury");
            configureMartialDamage(ability(0x1d), 6);
            selectHit("punch", "punches", "punches");
            break;
        }
        case 2:
        {
            fighter->valueAt14 = computeEnergy((player->flagsAt7C8 & 2u) != 0 ? 2000 : 0x578, 0);
            std::strcpy(messages.weaponName, "lightning feet");
            configureMartialDamage(ability(0x1e), 7);
            selectHit("kick", "kicks", "kicks");
            break;
        }
        case 3:
        {
            fighter->valueAt14 = computeEnergy((player->flagsAt7C8 & 2u) != 0 ? 0xa5a : 0x76c, 0);
            std::strcpy(messages.weaponName, "flying feet");
            configureMartialDamage(ability(0x23), 8);
            selectHit("jumpkick", "jumpkicks", "jumpkicks");
            break;
        }
        default:
        {
            const ItemRecord *weapon = player->weaponHand == 0 ? nullptr : runtime.get_item_data(player->weaponHand);
            if (!weapon)
            {
                if (player->weaponHand != 0)
                {
                    player->weaponHand = 0;
                }
                configureFists();
                break;
            }

            armourTotal = weapon->armourRatingAt342;
            fighter->minimumDamage = weapon->minimumHitAt33E;
            fighter->maximumDamage = weapon->maximumHitAt340;
            auto speed = static_cast<std::int32_t>(weapon->speedAt3DE);
            if ((player->flagsAt7C8 & 2u) != 0)
            {
                speed = mul32(speed, 3) / 2;
            }
            fighter->valueAt14 = computeEnergy(speed, weapon->energyAdditionAt320);
            if (static_cast<std::int32_t>(player->effectiveStrength) <
                static_cast<std::int32_t>(weapon->minimumStrengthAt3A0))
            {
                const auto shortage = static_cast<std::int32_t>(weapon->minimumStrengthAt3A0) -
                                      static_cast<std::int32_t>(player->effectiveStrength);
                const auto multiplier = add32(mul32(shortage, 3), 200);
                fighter->valueAt14 = unsignedLowProductDivide(multiplier, fighter->valueAt14, 200);
                strengthPenalty = true;
            }
            accuracy = weapon->accuracyAt39A;
            std::strcpy(messages.weaponName, weapon->name);
            if (weapon->hitMessageAt40C != 0)
            {
                hitMessage = runtime.getMessageData(weapon->hitMessageAt40C);
                if (hitMessage)
                {
                    copyHitMessage(*hitMessage);
                }
            }
            if (!hitMessage)
            {
                selectHit("attack", "attacks", "attacks");
            }
            if (weapon->missMessageAt410 != 0)
            {
                missMessage = runtime.getMessageData(weapon->missMessageAt410);
                if (missMessage)
                {
                    copyMissMessage(*missMessage);
                }
            }
            break;
        }
        }

        if (attackState.attackTypeAt4877E4 == 4)
        {
            char formatted[96]{};
            std::snprintf(formatted, sizeof formatted, "surprise %s", messages.hitToAttacker);
            std::strcpy(messages.hitToAttacker, formatted);
            std::snprintf(formatted, sizeof formatted, "surprise %s", messages.hitToDefender);
            std::strcpy(messages.hitToDefender, formatted);
            std::snprintf(formatted, sizeof formatted, "surprise %s", messages.hitToRoom);
            std::strcpy(messages.hitToRoom, formatted);
        }
        if (!missMessage)
        {
            if (player->weaponHand == 0)
            {
                selectMiss("swing at", "swings at", "swings at");
            }
            else
            {
                std::strcpy(messages.missToAttacker, messages.hitToAttacker);
                std::strcpy(messages.missToDefender, messages.hitToDefender);
                std::strcpy(messages.missToRoom, messages.hitToRoom);
            }
        }

        fighter->maximumDamage =
            add32(fighter->maximumDamage, (static_cast<std::int32_t>(player->effectiveStrength) - 50) / 10);
        const auto strengthDamage = ((static_cast<std::int32_t>(player->effectiveStrength) - 100) / 10) * 2;
        if (strengthDamage > 0)
        {
            fighter->minimumDamage = add32(fighter->minimumDamage, strengthDamage);
        }
        if (fighter->minimumDamage > fighter->maximumDamage)
        {
            fighter->minimumDamage = fighter->maximumDamage;
        }
        if (fighter->minimumDamage < 0)
        {
            fighter->minimumDamage = 0;
        }
        if (fighter->maximumDamage < 0)
        {
            fighter->maximumDamage = 0;
        }

        for (auto &itemNumber : player->wornItems)
        {
            if (itemNumber == 0)
            {
                continue;
            }
            const auto *item = runtime.get_item_data(itemNumber);
            if (!item)
            {
                itemNumber = 0;
                continue;
            }
            if (item->typeAt2F4 != 0)
            {
                continue;
            }
            armourTotal += item->armourRatingAt342;
            fighter->armor = add32(fighter->armor, item->damageResistanceAt39C);
            accuracy = add32(accuracy, item->accuracyAt39A);
            switch (item->armourType)
            {
            case 3:
            case 4:
            case 5:
            case 6:
                armourTypesThreeToSix = true;
                break;
            case 7:
                armourTypeSeven = true;
                break;
            case 8:
                armourTypeEight = true;
                break;
            case 9:
                armourTypeNine = true;
                break;
            default:
                break;
            }
        }

        if (attackState.attackTypeAt4877E4 == 4)
        {
            auto rating = add32(static_cast<std::int16_t>(player->stealth), player->effectiveAgility); // +0x5fa
            rating /= 2;
            if ((player->flagsAt7D4 & 0x40u) != 0)
            {
                rating = add32(rating, (player->flagsAt7D4 & 0x20u) != 0 ? 5 : -15);
            }
            rating = add32(rating, ability(0x74) / 2);
            fighter->attackRating = rating;
            if ((player->flagsAt6F4 & 0x8000u) != 0)
            {
                fighter->attackRating = sub32(fighter->attackRating, 10);
            }
        }
        else
        {
            if (accuracy == 0)
            {
                accuracy = 1;
            }
            const auto encumbrance = static_cast<std::int16_t>(player->encumbrancePercent);
            if (encumbrance < 33 && player->healthAtB0 > 0)
            {
                accuracy = add32(accuracy, 15 - encumbrance / 10);
                fighter->defensiveChanceAt20 = add32(fighter->defensiveChanceAt20, 10 - encumbrance / 10);
            }
            std::int32_t root = 0;
            while ((root + 1) * (root + 1) <= player->level)
            {
                ++root;
            }
            const auto combat = static_cast<std::int32_t>(profession->combatAt48);
            auto middle = add32(mul32(combat, 2), player->level / 2);
            middle = add32(middle, accuracy / 2);
            middle = sub32(middle, 2);
            middle = add32(middle, mul32(combat - 1, root));
            auto rating = add32((static_cast<std::int32_t>(player->effectiveStrength) - 50) / 3, mul32(middle, 2));
            rating = add32(rating, (static_cast<std::int32_t>(player->effectiveAgility) - 50) / 6);
            fighter->attackRating = rating;
        }

        const auto signedArmourTotal = signed32(armourTotal);
        if (attackState.attackTypeAt4877E4 == 4)
        {
            fighter->defenseRating = add32(signedArmourTotal / 10, static_cast<std::int16_t>(player->perception)) / 2;
        }
        else
        {
            fighter->defenseRating = signedArmourTotal / 10;
        }
        fighter->attackRating = add32(fighter->attackRating, static_cast<std::int16_t>(player->dynamicAt70A));
        auto defenseModifier = static_cast<std::int32_t>(static_cast<std::int16_t>(player->dynamicAt70C));
        if (attackState.attackTypeAt4877E4 == 4)
        {
            defenseModifier /= 4;
        }
        fighter->defenseRating = add32(fighter->defenseRating, defenseModifier);
        fighter->maximumDamage = add32(fighter->maximumDamage, static_cast<std::int16_t>(player->dynamicAt70E));
        fighter->armor = add32(fighter->armor, static_cast<std::int16_t>(player->dynamicAt7B6));
        fighter->armor =
            signedLowProductDivide(add32(static_cast<std::int16_t>(player->dynamicAt7B8), 100), fighter->armor, 100);

        std::int32_t secondary = 0;
        switch (attackState.attackTypeAt4877E4)
        {
        case 1:
            fighter->attackRating = add32(fighter->attackRating, ability(0x59, 0x5c, &secondary));
            fighter->minimumDamage = add32(fighter->minimumDamage, secondary);
            fighter->maximumDamage = add32(fighter->maximumDamage, secondary);
            break;
        case 2:
            fighter->attackRating = add32(fighter->attackRating, ability(0x5a, 0x5d, &secondary));
            fighter->minimumDamage = add32(fighter->minimumDamage, secondary);
            fighter->maximumDamage = add32(fighter->maximumDamage, secondary);
            break;
        case 3:
            fighter->attackRating = add32(fighter->attackRating, ability(0x5b, 0x5e, &secondary));
            fighter->minimumDamage = add32(fighter->minimumDamage, secondary);
            fighter->maximumDamage = add32(fighter->maximumDamage, secondary);
            break;
        default:
            break;
        }

        if (attackState.attackTypeAt4877E0 == 4)
        {
            fighter->valueAt14 = player->energyAtB8;
            // The backstab base and the surprise rating read stealth (+0x5fa), not martial arts.
            const auto baseDamage = add32(mul32(player->level, 2), static_cast<std::int16_t>(player->stealth) / 10);
            secondary = 0;
            const auto minimumAbility = ability(0x75, 0x76, &secondary);
            fighter->minimumDamage = add32(minimumAbility, add32(mul32(fighter->minimumDamage, 2), baseDamage));
            fighter->maximumDamage = add32(baseDamage, add32(mul32(fighter->maximumDamage, 2), secondary));
            if ((player->flagsAt7D4 & 0x40u) != 0 && (player->flagsAt7D4 & 0x20u) == 0)
            {
                fighter->minimumDamage = signedLowProductDivide(fighter->minimumDamage, 75, 100);
                fighter->maximumDamage = signedLowProductDivide(fighter->maximumDamage, 75, 100);
            }
            fighter->minimumDamage =
                unsignedLowProductDivide(static_cast<std::int32_t>(player->level) + 100, fighter->minimumDamage, 100);
            fighter->maximumDamage =
                unsignedLowProductDivide(static_cast<std::int32_t>(player->level) + 100, fighter->maximumDamage, 100);
        }
        else
        {
            const auto energyPercent = static_cast<std::int16_t>(player->dynamicAt7BA);
            if (energyPercent != 0)
            {
                fighter->valueAt14 = unsignedLowProductDivide(energyPercent, fighter->valueAt14, 100);
            }
        }

        const auto applyFrontRank = [&]
        {
            if (attackState.attackTypeAt4877E4 != 3)
            {
                fighter->attackRating = add32(fighter->attackRating, 15);
            }
            fighter->defenseBonus = sub32(fighter->defenseBonus, 10);
        };
        const auto applyBackRank = [&]
        {
            if (attackState.attackTypeAt4877E4 != 3)
            {
                fighter->attackRating = sub32(fighter->attackRating, 10);
            }
            fighter->defenseBonus = add32(fighter->defenseBonus, 15);
        };
        if (player->groupRankAt6AC != 0)
        {
            if (player->groupRankAt6AC != 2)
            {
                applyFrontRank();
            }
            applyBackRank();
        }

        std::string_view lightDescription;
        if ((player->flagsAt6F4 & 0x1000u) != 0 ||
            get_light_level(-1, player, lightDescription, runtime, runtime, runtime, runtime) > 900)
        {
            fighter->attackRating = sub32(fighter->attackRating, 10);
            fighter->defenseBonus = sub32(fighter->defenseBonus, 10);
        }

        auto armorAbility = static_cast<std::int32_t>(static_cast<std::int16_t>(player->dynamicAt7BC));
        if (armorAbility != 0)
        {
            if (armourTypeNine)
            {
                armorAbility /= 4;
            }
            else if (armourTypeSeven || armourTypeEight)
            {
                armorAbility /= 3;
            }
            else if (armourTypesThreeToSix)
            {
                armorAbility /= 2;
            }
            if (attackState.attackTypeAt4877E4 == 4)
            {
                armorAbility /= 4;
            }
            fighter->defenseRating = add32(fighter->defenseRating, armorAbility);
        }
        fighter->attackerModifierAt248 = static_cast<std::int16_t>(player->dynamicAt7BE);

        const auto encumbranceHalf = static_cast<std::int16_t>(player->encumbrancePercent) / 2;
        fighter->valueAt14 = unsignedLowProductDivide(add32(encumbranceHalf, 75), fighter->valueAt14, 100);
        if (static_cast<std::uint32_t>(fighter->valueAt14) < 200u &&
            static_cast<std::int16_t>(player->encumbrancePercent) < 67 && !strengthPenalty)
        {
            auto bonus =
                add32(200 - fighter->valueAt14, (static_cast<std::int32_t>(player->effectiveAgility) - 50) / 10);
            if (bonus > 20)
            {
                bonus = 20;
            }
            if (static_cast<std::int16_t>(player->encumbrancePercent) < 33)
            {
                fighter->criticalChance = add32(fighter->criticalChance, bonus);
            }
            else
            {
                fighter->criticalChance = add32(fighter->criticalChance, bonus / 2);
            }
            weaponTooFast = true;
        }
        if (attackState.attackTypeAt4877E4 != 4 && (player->flagsAt700 & 4u) == 0)
        {
            fighter->valueAt14 = unsignedLowProductDivide(fighter->valueAt14, 110, 100);
        }
        if (attackState.attackTypeAt4877E4 == 6)
        {
            fighter->valueAt14 = mul32(fighter->valueAt14, 2);
        }
        else if (attackState.attackTypeAt4877E4 == 7)
        {
            fighter->valueAt14 = player->energyAtB8;
        }

        // Byte +0x7c9 bit 1 is word flag 0x0200.
        if ((player->flagsAt7C8 & 0x0200u) != 0)
        {
            const auto penalty = runtime.combatRatingPenalty();
            fighter->attackRating = fighter->attackRating < penalty ? 0 : sub32(fighter->attackRating, penalty);
            fighter->defenseRating = fighter->defenseRating < penalty ? 0 : sub32(fighter->defenseRating, penalty);
        }
        if (static_cast<std::uint32_t>(fighter->valueAt14) < 200u)
        {
            fighter->valueAt14 = 200;
        }
        if (static_cast<std::uint32_t>(player->energyAtB8) < static_cast<std::uint32_t>(fighter->valueAt14))
        {
            fighter->valueAt14 = player->energyAtB8;
        }
        return true;
    }

    // 0042b43e. Converts one active monster and one of the known monster's five
    // attack profiles into the shared 0x24c-byte combat representation.
    bool move_monster_to_fighter(const MonsterRecord *monster, FighterView *fighter, std::int32_t attackIndex,
                                 std::int8_t requestedMode, const AttackCommandState &attackState,
                                 std::int32_t ratingPenalty, MonsterRecords &monsters, SpellRecords &spells,
                                 ItemRecords &items, MessageCache &messages)
    {
        class Children final : public MonsterFighterChildren
        {
            public:
                Children(const MonsterRecord *monster, MonsterRecords &monsters, SpellRecords &spells,
                         ItemRecords &items, MessageCache &messages)
                    : m_monster(monster), m_monsters(monsters), m_spells(spells), m_items(items), m_messages(messages)
                {
                }

                void setKnown(const KnownMonsterRecord *record) override
                {
                    known = record;
                }

                const KnownMonsterRecord *known = nullptr;

                std::int32_t abilityValue(std::uint32_t ability) override
                {
                    return get_monster_ability_value(ability, 0, m_monster, known, m_monsters, m_spells, m_items);
                }

                bool hasAbility(std::uint32_t ability) override
                {
                    return monster_has_ability(ability, 0, *m_monster, known, m_monsters, m_spells, m_items);
                }

                const MessageRecord *messageData(std::uint32_t number) override
                {
                    return m_messages.get_message_data(number);
                }

            private:
                const MonsterRecord *m_monster;
                MonsterRecords &m_monsters;
                SpellRecords &m_spells;
                ItemRecords &m_items;
                MessageCache &m_messages;
        };

        Children children(monster, monsters, spells, items, messages);
        return move_monster_to_fighter(monster, fighter, attackIndex, requestedMode, attackState, ratingPenalty,
                                       monsters, items, children);
    }

    bool move_monster_to_fighter(const MonsterRecord *monster, FighterView *fighter, std::int32_t attackIndex,
                                 std::int8_t requestedMode, const AttackCommandState &attackState,
                                 std::int32_t ratingPenalty, MonsterRecords &monsters, ItemRecords &items,
                                 MonsterFighterChildren &children)
    {
        if (!monster || !fighter || attackIndex < 0 || attackIndex >= 5)
        {
            return false;
        }
        const auto *known = monsters.get_known_monster_data(monster->templateId);
        if (!known)
        {
            return false;
        }
        children.setKnown(known);

        const auto ability = [&](std::uint32_t number) { return children.abilityValue(number); };
        fighter->defenseBonus = 0;
        if (static_cast<std::int8_t>(monster_fighter_alignment_mode(*known)) != requestedMode)
        {
            if (requestedMode == 0)
            {
                fighter->defenseBonus = ability(0x19);
            }
            // For mode zero the DLL immediately overwrites ability 25 with 24.
            if (requestedMode == 0 || requestedMode == 2)
            {
                fighter->defenseBonus = ability(0x18);
            }
        }
        if (children.hasAbility(9))
        {
            fighter->defenseBonus += 10;
        }

        const auto copyText = [](auto &destination, const auto &source)
        {
            constexpr auto destinationSize = sizeof destination;
            constexpr auto sourceSize = sizeof source;
            std::size_t length = 0;
            while (length < sourceSize && source[length] != '\0')
            {
                ++length;
            }
            if (length >= destinationSize)
            {
                length = destinationSize - 1;
            }
            std::memcpy(destination, source, length);
            destination[length] = '\0';
        };
        auto &text = fighter->detailsAt28.messages;
        bool hitMessageLoaded = false;
        bool missMessageLoaded = false;
        const auto *weapon = monster->equipmentAtB0 == 0 ? nullptr : items.get_item_data(monster->equipmentAtB0);
        if (weapon)
        {
            copyText(text.weaponName, weapon->name);
            if (weapon->hitMessageAt40C != 0)
            {
                if (const auto *message = children.messageData(weapon->hitMessageAt40C))
                {
                    copyText(text.hitToAttacker, message->line1);
                    copyText(text.hitToDefender, message->line2);
                    copyText(text.hitToRoom, message->line3);
                    hitMessageLoaded = true;
                }
            }
            if (weapon->missMessageAt410 != 0)
            {
                if (const auto *message = children.messageData(weapon->missMessageAt410))
                {
                    copyText(text.missToAttacker, message->line1);
                    copyText(text.missToDefender, message->line2);
                    copyText(text.missToRoom, message->line3);
                    missMessageLoaded = true;
                }
            }
        }
        else
        {
            text.weaponName[0] = '\0';
        }
        if (!hitMessageLoaded)
        {
            text.hitToAttacker[0] = '\0';
            text.hitToDefender[0] = '\0';
            text.hitToRoom[0] = '\0';
        }
        if (!missMessageLoaded)
        {
            copyText(text.missToAttacker, text.hitToAttacker);
            copyText(text.missToDefender, text.hitToDefender);
            copyText(text.missToRoom, text.hitToRoom);
        }

        const auto profile = static_cast<std::size_t>(attackIndex);
        fighter->attackRating = known->attackRatingsAt12E[profile];
        if (attackState.attackTypeAt4877E4 == 4)
        {
            // The DLL reads only the low byte of the backstab defence word.
            fighter->defenseRating =
                (monster->defenseRatingAt10C / 2 +
                 static_cast<std::int32_t>(static_cast<std::uint8_t>(known->backstabDefenseAt72)) * 2) /
                2;
        }
        else
        {
            fighter->defenseRating = monster->defenseRatingAt10C;
        }
        fighter->armor = static_cast<std::int32_t>(monster->armorAt10A) * 10;
        fighter->valueAt10 = static_cast<std::int32_t>(monster->experienceRewardAt110 * monster->levelAt08);
        fighter->valueAt14 = known->attackEnergyAt190[profile];
        fighter->minimumDamage = known->attackMinimumDamageAt13E[profile];
        fighter->maximumDamage = known->attackMaximumDamageAt148[profile];
        fighter->defensiveChanceAt20 = ability(0x22);
        fighter->criticalChance = 0;

        const auto addWrapped = [](std::int32_t left, std::int32_t right)
        { return static_cast<std::int32_t>(static_cast<std::uint32_t>(left) + static_cast<std::uint32_t>(right)); };
        fighter->attackRating = addWrapped(fighter->attackRating, ability(0x16));
        fighter->attackRating = addWrapped(fighter->attackRating, ability(0x69));
        fighter->attackRating = addWrapped(fighter->attackRating, ability(0x6a));
        fighter->defenseRating = addWrapped(fighter->defenseRating, ability(2));
        const auto damageBonus = ability(4);
        fighter->minimumDamage = addWrapped(fighter->minimumDamage, damageBonus);
        fighter->maximumDamage = addWrapped(fighter->maximumDamage, damageBonus);
        fighter->armor = addWrapped(fighter->armor, ability(7));
        fighter->attackerModifierAt248 = ability(0x68);

        const auto energyPercent = ability(0x57);
        if (energyPercent != 0)
        {
            const auto lowProduct =
                static_cast<std::uint32_t>(static_cast<std::uint64_t>(static_cast<std::uint32_t>(energyPercent)) *
                                           static_cast<std::uint32_t>(fighter->valueAt14));
            auto scaled = lowProduct / 100u;
            if (scaled > known->energyAt7A)
            {
                scaled = known->energyAt7A;
            }
            fighter->valueAt14 = static_cast<std::int32_t>(scaled);
        }

        // Byte +0x129 bit 1 is dword flag 0x200.
        if ((monster->flagsAt128 & 0x00000200u) != 0)
        {
            fighter->attackRating = fighter->attackRating < ratingPenalty ? 0 : fighter->attackRating - ratingPenalty;
            fighter->defenseRating =
                fighter->defenseRating < ratingPenalty ? 0 : fighter->defenseRating - ratingPenalty;
        }
        return true;
    }

    // 0042b345: both attack selectors and the shared result byte are reset before
    // building the temporary 0x24c-byte fighter view.
    bool FighterConstructionRuntime::movePlayerToFighter(PlayerRecord *player, FighterView *fighter,
                                                         std::int8_t requestedMode,
                                                         const AttackCommandState &attackState, bool &weaponTooFast)
    {
        return move_player_to_fighter(player, fighter, requestedMode, attackState, weaponTooFast, *this);
    }

    bool is_weapon_too_fast_for_user(PlayerRecord *player, AttackCommandState &attackState,
                                     FighterConstructionRuntime &runtime)
    {
        bool weaponTooFast = false;
        attackState.setBoth(5);
        FighterView fighter{};
        const auto mode = player ? player_fighter_alignment_mode(*player) : 0;
        runtime.movePlayerToFighter(player, &fighter, static_cast<std::int8_t>(mode), attackState, weaponTooFast);
        return weaponTooFast;
    }

    // 0042b394.
    void display_attack_values(int user, PlayerRecords &players, AttackCommandState &attackState,
                               FighterConstructionRuntime &runtime, BufferedGameOutput &output)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }

        FighterView fighter{};
        bool ignoredWeaponSpeed = false;
        runtime.movePlayerToFighter(player, &fighter, static_cast<std::int8_t>(player_fighter_alignment_mode(*player)),
                                    attackState, ignoredWeaponSpeed);

        output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
        output.append("\x1b[[\x1b[1m| \b \b \b]\x1b[[\x1b[31m| \b \b \b]");
        // Three native prf calls (00481662, 00481673, 00481684).
        char line[96]{};
        std::snprintf(line, sizeof line, "AV %-5d DV %-5d ", fighter.attackRating, fighter.defenseRating);
        output.append(line);
        std::snprintf(line, sizeof line, "DR %-5d DG %-4d ", fighter.armor, fighter.defensiveChanceAt20);
        output.append(line);
        std::snprintf(line, sizeof line, "EU %-5d D %5d/%-5d CR %3d\r", fighter.valueAt14, fighter.minimumDamage,
                      fighter.maximumDamage, fighter.criticalChance);
        output.append(line);
        output.tell_user(output.currentUser());
    }

    // 00434af7. Health maximum is interpreted as a signed word in this display;
    // maximum mana uses the DLL's unsigned division.
    void show_health(int user, PlayerRecords &players, ClassRecords &classes, BufferedGameOutput &output)
    {
        const auto *player = players.get_player(user);
        const auto maximumHealth = player ? static_cast<std::int16_t>(player->maximumHitPoints) : 0;
        if (!player || maximumHealth == 0)
        {
            return;
        }
        const auto *profession = classes.get_class_data(player->classId);
        if (!profession)
        {
            return;
        }

        output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                      "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
        const auto healthPercent = (static_cast<std::int32_t>(player->healthAtB0) * 100) / maximumHealth;
        char line[192]{};
        if (player->maximumMana == 0)
        {
            std::snprintf(line, sizeof line, "Health: %5d/%-5d [%d%%]\r", player->healthAtB0, maximumHealth,
                          healthPercent);
        }
        else
        {
            const auto manaPercent =
                (static_cast<std::int32_t>(player->currentMana) * 100) / static_cast<std::int32_t>(player->maximumMana);
            std::snprintf(line, sizeof line, "Health: %5d/%-5d [%d%%]  %s: %3d/%-3d [%d%%]\r", player->healthAtB0,
                          maximumHealth, healthPercent, profession->magicType == 5 ? "Kai" : "Mana",
                          player->currentMana, static_cast<int>(player->maximumMana), manaPercent);
        }
        output.append(line);
        output.tell_user(user);
    }

    // 0046f291. The displayed value is the remainder left after extracting whole
    // billions, matching the mutation of the native argument register.
    void add_quest_exp(int user, std::uint32_t amount, bool display, PlayerRecords &players, PromptedGameOutput &output)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }
        constexpr std::uint32_t billion = 1000000000;
        if ((player->flagsAt7D4 & 0x2000u) != 0)
        {
            while (amount >= billion)
            {
                amount -= billion;
                ++player->experienceBillions;
            }
            player->experienceRemainder += amount;
            if (player->experienceRemainder >= billion)
            {
                player->experienceRemainder -= billion;
                ++player->experienceBillions;
            }
        }
        if (display)
        {
            // Two native prf calls: the ANSI prefix and "You gain %s experience.\r"
            // with spr("%ld") of the remaining amount.
            output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
            output.append("You gain " + std::to_string(static_cast<std::int32_t>(amount)) + " experience.\r");
            output.prf_prompt(user);
            output.tell_user(user);
        }
    }

    // 0043fc13. targetType is the low byte used to index None/User/Monster/Item.
    void silly_spell(int user, const SpellRecord *spell, std::uint8_t targetType, SillySpellRuntime &runtime)
    {
        static constexpr const char *targets[] = {"None", "User", "Monster", "Item"};
        const auto *target = targetType < 4 ? targets[targetType] : "Unknown";
        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                       "\x1b[[\x1b[1;31m| \b \b \b \b]");
        runtime.append("This is a silly spell, why would you do that?\r");
        runtime.append("Please report the spell you just cast and the target (user/monster)\r");
        runtime.append("to the sysop so they can remedy the situation.\r");
        runtime.tell_user(user);
        std::string diagnostic = "Silly Spell Cast";
        if (spell)
        {
            diagnostic += std::string(": ") + spell->name;
        }
        diagnostic += " [";
        diagnostic += target;
        diagnostic += ']';
        runtime.internalError(diagnostic, -1);
    }

    // 00420ddf: preserve the original gate and callback order.
    void cleanup_when_user_leaves(int user, PlayerRecords &players, UserLeaveRuntime &runtime)
    {
        const auto *player = players.get_player(user);
        if (!player || player->bbsName[0] == '\0' || player->effectiveStrength == 5 ||
            (player->flagsAt700 & 0x2000) == 0)
        {
            return;
        }

        runtime.killAutocombatAgainst(user);
        runtime.stopDraggingUser(user);
        runtime.stopFollowing(user, -1);
        runtime.clearGangInvitations(user, 0);
        runtime.dismissUsersAngels(user);
        runtime.cleanupPendingCommands(user);
        runtime.killAutocombat(user, true);
    }

} // namespace wccmmud
