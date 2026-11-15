#include "character_methods.hpp"
#include "direction_aliases.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <optional>
#include <stdexcept>

namespace wccmmud
{
    namespace
    {
        // Local equivalent of strtok's delimiter skipping and in-place token ending.
        // The original title code ignores the first pipe-token return pointer, so
        // leading pipe characters must stay in the male/fallback text.
        std::optional<std::size_t> nextToken(std::string &text, std::size_t &cursor, std::string_view delimiters)
        {
            while (cursor < text.size() && text[cursor] != '\0' &&
                   delimiters.find(text[cursor]) != std::string_view::npos)
            {
                ++cursor;
            }
            if (cursor == text.size() || text[cursor] == '\0')
            {
                return std::nullopt;
            }
            const auto start = cursor;
            while (cursor < text.size() && text[cursor] != '\0' &&
                   delimiters.find(text[cursor]) == std::string_view::npos)
            {
                ++cursor;
            }
            if (cursor < text.size() && text[cursor] != '\0')
            {
                text[cursor++] = '\0';
            }
            return start;
        }

        bool carriesMovementSound(std::uint16_t exitType)
        {
            switch (exitType)
            {
            case 0:
            case 3:
            case 4:
            case 7:
            case 9:
            case 11:
                return true;
            default:
                return false;
            }
        }

        void appendMovement(int direction, BufferedGameOutput &output)
        {
            if (direction == 8)
            {
                output.append("You hear movement above you!\r");
            }
            else if (direction == 9)
            {
                output.append("You hear movement below you!\r");
            }
            else
            {
                output.append(std::string("You hear movement to the ") + direction_name(direction) + ".\r");
            }
        }
    } // namespace

    // 00416ac7: a failed player lookup returns room number 1.
    std::uint32_t get_player_room(int user, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        return player ? player->roomNumber : 1;
    }

    // 00416ae6: validate destination before changing either field. Peeking passes
    // skipEntryEffects=1, suppressing history, room spells and the HP snapshot.
    void set_player_room(int user, std::uint32_t room, std::uint32_t map, std::uint8_t skipEntryEffects,
                         PlayerRecords &players, RoomRecords &rooms, const RoomChangeSettings &settings,
                         RoomChangeRuntime &runtime)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }
        const auto *destination = rooms.get_room_data(room, map);
        if (!destination)
        {
            return;
        }
        if (skipEntryEffects == 0)
        {
            std::copy_backward(player->previousMaps, player->previousMaps + 19, player->previousMaps + 20);
            player->previousMaps[0] = map;
            std::copy_backward(player->previousRooms, player->previousRooms + 19, player->previousRooms + 20);
            player->previousRooms[0] = room;
            if ((destination->flagsAt564 & 0x20) != 0)
            {
                const auto *previous = rooms.get_room_data(player->roomNumber, player->mapNumber);
                if (previous && previous->spellAt600 != destination->spellAt600)
                {
                    runtime.room_cast_on_user(user, static_cast<std::uint16_t>(destination->spellAt600));
                }
            }
            if (destination->roomType == 5 && settings.saveHitPointsOnType5Entry)
            {
                const auto *previous = rooms.get_room_data(player->roomNumber, player->mapNumber);
                if (previous && previous->roomType != 5)
                {
                    player->savedHitPointsAt712 = player->healthAtB0;
                }
            }
        }
        player->roomNumber = room;
        player->mapNumber = map;
    }

    // 0046d968: use part zero only; blank CR/LF runs do not consume a level.
    std::string get_class_title(std::uint32_t classId, std::int32_t level, std::uint8_t sex, ClassRecords &classes,
                                TextBlockTable &blocks, TitleFormatter &formatter)
    {
        const auto *profession = classes.get_class_data(classId);
        // The missing-class path also skips depad in the original.
        if (!profession)
        {
            return "Apprentice";
        }
        if (profession->titleTextBlock != 0)
        {
            if (auto block = get_text_block(blocks, profession->titleTextBlock, 0))
            {
                std::size_t cursor = 0;
                auto line = nextToken(block->text, cursor, "\r\n");
                std::int32_t lineNumber = 1;
                while (lineNumber < level && line)
                {
                    ++lineNumber;
                    line = nextToken(block->text, cursor, "\r\n");
                }
                if (lineNumber == level && line)
                {
                    std::string titleLine(block->text.c_str() + *line);
                    std::size_t pipeCursor = 0;
                    nextToken(titleLine, pipeCursor, "|"); // intentionally ignore returned start
                    std::optional<std::size_t> female;
                    if (sex == 'F')
                    {
                        female = nextToken(titleLine, pipeCursor, "|");
                    }
                    std::string title(titleLine.c_str() + female.value_or(0));
                    formatter.depad(title);
                    return title;
                }
            }
        }
        std::string title;
        if (level == 1)
        {
            title = "Apprentice";
        }
        else if (level < 8)
        {
            title = "Adventurer";
        }
        else if (level < 12)
        {
            title = sex == 'F' ? "Lady" : "Lord";
        }
        else
        {
            title = "Master";
        }
        formatter.depad(title);
        return title;
    }

    // 0041a2d1: despite its name, this body contains NO random call.
    void roll_stats(int user, PlayerRecords &players, SpellRecords &spells, RaceRecords &races, ClassRecords &classes,
                    ItemRecords &items, DynamicPlayerStats &dynamic, TextBlockTable &blocks, CharacterRuntime &runtime)
    {
        auto *p = players.get_player(user);
        if (!p)
        {
            return;
        }
        const auto *race = races.get_race_data(p->raceId);
        if (!race)
        {
            return;
        }
        p->effectiveIntellect = race->minimumIntellect;
        p->effectiveWillpower = race->minimumWillpower;
        p->effectiveStrength = race->minimumStrength;
        p->effectiveHealth = race->minimumHealth;
        p->effectiveAgility = race->minimumAgility;
        p->effectiveCharm = race->minimumCharm;
        p->intellect = p->effectiveIntellect;
        p->willpower = p->effectiveWillpower;
        p->strength = p->effectiveStrength;
        p->health = p->effectiveHealth;
        p->agility = p->effectiveAgility;
        p->charm = p->effectiveCharm;
        p->characterPointsAt6E2 = race->startingCharacterPoints;
        p->characterPointsAt6FA = race->startingCharacterPoints;
        if (p->level < 2)
        {
            if (const auto *profession = classes.get_class_data(p->classId))
            {
                p->hitPointBonusAt724 = static_cast<std::uint8_t>(profession->maximumHitPoints);
            }
        }
        p->sex = runtime.accountSex(user);
        runtime.rollSecondaryStats(user, players, spells, races, classes, items, dynamic);
        const auto title = runtime.classTitle(p->classId, p->level, p->sex, classes, blocks);
        // DLL sprintf is unbounded. Fail explicitly on invalid title data instead
        // of overwriting the next fields of the logical player record.
        if (title.size() >= sizeof(p->title))
        {
            throw std::length_error("Class title exceeds player field");
        }
        std::memcpy(p->title, title.c_str(), title.size() + 1);
    }

    void CharacterRuntime::rollSecondaryStats(int user, PlayerRecords &players, SpellRecords &spells,
                                              RaceRecords &races, ClassRecords &classes, ItemRecords &items,
                                              DynamicPlayerStats &dynamic)
    {
        calculate_secondary_stats(user, 0, players, spells, races, classes, items, dynamic);
    }

    // 00436c47: broadcast into adjacent rooms on the supplied map, using the
    // opposite direction (DLL table 0047fe94), not the direction of travel.
    void display_entry_movement(int excludedExit, std::uint32_t room, std::uint32_t map, RoomRecords &rooms,
                                RoomBroadcast &output)
    {
        const auto *record = rooms.get_room_data(room, map);
        if (!record)
        {
            return;
        }
        constexpr int opposite[]{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};
        for (int i = 0; i < 10; ++i)
        {
            if (i == excludedExit || record->exitRooms[i] == 0 || !carriesMovementSound(record->exitTypes[i]))
            {
                continue;
            }
            output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[0;35m| \b \b \b \b]");
            appendMovement(opposite[i], output);
            output.tell_room(map, record->exitRooms[i], -1, -1, 0, 1, 1, 0xff);
        }
    }

    // 00436d36: preserve the DLL's impossible bit test. Lookups still happen;
    // replacing this whole function with a no-op would discard their side effects.
    void display_movement(const void *movementContext, const RoomRecord *room, int excludedExit, PlayerRecords &players,
                          GameSessions &sessions, BufferedGameOutput &output)
    {
        if (!movementContext || !room)
        {
            return;
        }
        for (int i = 0; i < 10; ++i)
        {
            if (i == excludedExit || room->exitRooms[i] == 0 || !carriesMovementSound(room->exitTypes[i]))
            {
                continue;
            }
            for (int user = 0; user < sessions.terminalCount(); ++user)
            {
                if (!is_active_game_user(user, sessions))
                {
                    continue;
                }
                const auto *player = players.get_player(user);
                if (!player || player->roomNumber != room->exitRooms[i] || player->mapNumber != room->mapNumber ||
                    player->movementBlockAt5F6 != 0)
                {
                    continue;
                }
                // movsx flags; cmp eax,1; sbb eax,eax; neg eax => 0 or 1.
                // Then test al,4 is always false, even when flags contains bit 2.
                const auto comparison = static_cast<std::uint8_t>(player->flagsAt6F4 == 0);
                if ((comparison & 4) == 0)
                {
                    continue;
                }
                output.append("\x1b[[\x1b[35m| \b \b \b]");
                appendMovement(i, output);
                // There is no tell_user call in this DLL body.
            }
        }
    }

    // 0043577b: these visibility exceptions do NOT require a nonzero exit room.
    bool secret_visible_exit(const RoomRecord &room, std::size_t exit)
    {
        if (exit >= 10)
        {
            throw std::out_of_range("Exit index");
        }
        if (room.exitTypes[exit] == 6 && (room.exitParameters[exit] & 12) != 0)
        {
            return true;
        }
        if (room.exitTypes[exit] == 9 && room.exitStates[exit] != 2)
        {
            return true;
        }
        return room.exitTypes[exit] == 16 && room.exitVisibilityAt3B0[exit] == 0;
    }

    // 004357de: secret-visible succeeds before the zero-destination check.
    bool visible_exit(const RoomRecord &room, std::size_t exit)
    {
        if (secret_visible_exit(room, exit))
        {
            return true;
        }
        if (room.exitRooms[exit] == 0)
        {
            return false;
        }
        switch (room.exitTypes[exit])
        {
        case 9:
        case 12:
        case 6:
        case 16:
        case 10:
            return false;
        default:
            return true;
        }
    }

    // 00420e4c. This is the command's coarse exit gate. More detailed door,
    // lock, and special-exit handling occurs later in the movement path.
    bool player_can_move_direction(const PlayerRecord *player, std::size_t direction, RoomRecords &rooms)
    {
        if (!player || direction >= 10)
        {
            return false;
        }
        const auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->exitRooms[direction] == 0)
        {
            return false;
        }

        switch (room->exitTypes[direction])
        {
        case 1:
        case 10:
        case 12:
            return false;
        case 6:
            return (room->exitParameters[direction] & (1u | 4u | 8u)) != 0;
        case 9:
            switch (static_cast<std::int16_t>(room->exitStates[direction]))
            {
            case 0:
            case 1:
            case 3:
            case 4:
                return true;
            default:
                return false;
            }
        default:
            return true;
        }
    }

    // 004172ff. Besides access checks, this method performs the two room-driven
    // monster generation passes before the player is actually moved.
    bool user_allowed_in_room(int user, std::uint32_t room, std::uint32_t map, std::int32_t previousRoomType,
                              bool skipRestrictions, AutocombatState &combat, const EvilEntry *evil,
                              const RoomEntrySettings &settings, RoomEntryRuntime &runtime)
    {
        auto *destination = runtime.get_room_data(room, map);
        auto *healthRecord = runtime.get_player(user);
        if (!destination)
        {
            return false;
        }

        if (destination->roomType == 2 && healthRecord &&
            destination->levelOrGeneratorMaximumAt464 < healthRecord->level)
        {
            runtime.append("You have progressed too far for this room.\r");
            runtime.tell_user(user);
            return false;
        }

        if (destination->entryMonsterAt5C8 != 0 && (destination->flagsAt564 & 0x08u) == 0)
        {
            runtime.generateMonster(room, map, 0, static_cast<std::int32_t>(destination->entryMonsterAt5C8), 0, 0x7fff,
                                    -1, 0, false);
            if (destination->mapNumber != map || destination->roomNumber != room)
            {
                destination = runtime.get_room_data(room, map);
            }
        }
        if (!destination)
        {
            return false;
        }

        if (destination->roomType == 3)
        {
            bool occupied = false;
            for (int other = 0; other < runtime.terminalCount(); ++other)
            {
                if (!is_active_game_user(other, runtime))
                {
                    continue;
                }
                // EDI is reused for these lookups in the DLL and is not restored.
                // Its final value is consequently used by the later arena HP gate.
                healthRecord = runtime.get_player(other);
                if (healthRecord && healthRecord->roomNumber == room && healthRecord->mapNumber == map)
                {
                    occupied = true;
                }
            }
            if (!occupied)
            {
                int successful = 0;
                for (;;)
                {
                    const auto generated = runtime.generateMonster(
                        room, map, destination->generatorOwnerAt560,
                        static_cast<std::int32_t>(destination->generatorMonsterAt468),
                        destination->generatorArgumentAt462, destination->levelOrGeneratorMaximumAt464, -1, 0, false);
                    if (generated == 0 || successful >= 15)
                    {
                        break;
                    }
                    ++successful;
                }
            }
            if (destination->mapNumber != map || destination->roomNumber != room)
            {
                destination = runtime.get_room_data(room, map);
            }
        }
        if (!destination)
        {
            return false;
        }

        if (!skipRestrictions)
        {
            if (settings.combatRoomPolicy != 2 && (destination->flagsAt564 & 0x01u) != 0)
            {
                if (is_inside_autocombat(user, combat))
                {
                    runtime.append("You may not enter that room while in combat.\r");
                    runtime.tell_user(user);
                    return false;
                }
                if (is_in_retaliation(user, evil))
                {
                    runtime.append("You may not enter that room during a retaliation time-period.\r");
                    runtime.tell_user(user);
                    return false;
                }
            }

            if (settings.arenaTransitionsEnabled && previousRoomType == 5 && destination->roomType != 5)
            {
                runtime.killAutocombatAgainst(user, combat);
                runtime.killAutocombat(user, true, combat);
            }

            if (settings.arenaTransitionsEnabled && destination->roomType == 5 && previousRoomType != 5)
            {
                if (healthRecord)
                {
                    const auto maximum = static_cast<std::int16_t>(healthRecord->maximumHitPoints);
                    if (healthRecord->healthAtB0 < maximum / 2)
                    {
                        runtime.append("You are not healthy enough to enter that room.\r");
                        runtime.tell_user(user);
                        return false;
                    }
                }
                if (is_in_retaliation(user, evil))
                {
                    runtime.append("You may not enter that room during a retaliation time-period.\r");
                    runtime.tell_user(user);
                    return false;
                }
            }
        }
        return true;
    }

    // 004034cc. Capable 80x23 terminals receive an in-place four-column update;
    // other terminals receive the complete explanatory line.
    void display_remaining_character_points(const PlayerRecord &player, std::uint32_t pointsUsed,
                                            const HostDisplayCapabilities &display, BufferedGameOutput &output)
    {
        const auto initialBits = static_cast<std::uint32_t>(
            static_cast<std::int32_t>(static_cast<std::int16_t>(player.characterPointsAt6FA)));
        const auto remainingBits = initialBits - pointsUsed;
        std::int32_t remaining = 0;
        std::memcpy(&remaining, &remainingBits, sizeof(remaining));
        char text[64]{};
        if ((display.flagsAtD0 & 1u) != 0 && display.rowsAtD3 >= 23 && display.columnsAtD1 >= 80)
        {
            output.append("\x1b[20;33f");
            output.append("\x1b[[\x1b[0m| \b \b \b]");
            std::snprintf(text, sizeof(text), "%4d", remaining);
        }
        else
        {
            std::snprintf(text, sizeof(text), "\r\nYou have %d CP to distribute.\r\n", remaining);
        }
        output.append(text);
        output.tell_user(output.currentUser());
    }

    // 0043c91d. When a user number is supplied it replaces the optional record.
    void knock_player_down(int user, PlayerRecord *player, PlayerRecords &players, RoomBroadcast &output)
    {
        if (user != -1)
        {
            player = players.get_player(user);
        }
        if (!player)
        {
            return;
        }
        player->queuedExitAt6F6 = -1;
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0402u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        player->draggedUser = -1;
        // Five native prf calls: one combined ANSI string, "%s drops to the ground!",
        // the bell, the reset ANSI string and the carriage return.
        output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                      "\x1b[[\x1b[0;37m| \b \b \b \b]"
                      "\x1b[[\x1b[41m| \b \b \b]");
        output.append(std::string(player->name) + " drops to the ground!");
        output.append("\a");
        output.append("\x1b[[\x1b[40m| \b \b \b]");
        output.append("\r");
        output.tell_room(player->mapNumber, player->roomNumber, -1, -1, 0, 1, 1, 0xff);
    }

    // 00472bbc: exact half and quarter boundaries select the lower band.
    std::string_view get_hp_colour(std::int32_t current, std::int32_t maximum, std::size_t style)
    {
        static constexpr std::array<std::string_view, 4> high{"", "", "\x1b[[\x1b[1;36m| \b \b \b \b]",
                                                              "\x1b[[\x1b[1;36m| \b \b \b \b]"};
        static constexpr std::array<std::string_view, 4> medium{
            "\x1b[[\x1b[1;37m| \b \b \b \b]", "\x1b[[\x1b[1;37m| \b \b \b \b]", "\x1b[[\x1b[0;37m| \b \b \b \b]",
            "\x1b[[\x1b[0;37m| \b \b \b \b]"};
        static constexpr std::array<std::string_view, 4> low{
            "\x1b[[\x1b[1;31m| \b \b \b \b]", "\x1b[[\x1b[1;31m| \b \b \b \b]", "\x1b[[\x1b[1;31m| \b \b \b \b]",
            "\x1b[[\x1b[1;31m| \b \b \b \b]"};
        if (current > maximum / 2)
        {
            return high.at(style);
        }
        if (current > maximum / 4)
        {
            return medium.at(style);
        }
        return low.at(style);
    }

    // 0043b4e6: append the heading and nonempty description lines; do not tell_user.
    void display_spell_desc(std::uint32_t number, SpellRecords &spells, BufferedGameOutput &output)
    {
        const auto *spell = spells.get_spell_data(number);
        if (!spell)
        {
            return;
        }
        output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
        if (spell->shortName[0] != '\0')
        {
            output.append(std::string(spell->name) + " (" + spell->shortName + "):\r");
        }
        else
        {
            output.append(std::string(spell->name) + ":\r");
        }
        if (spell->description1[0] != '\0')
        {
            output.append(std::string(spell->description1) + '\r');
        }
        if (spell->description2[0] != '\0')
        {
            output.append(std::string(spell->description2) + '\r');
        }
    }

} // namespace wccmmud
