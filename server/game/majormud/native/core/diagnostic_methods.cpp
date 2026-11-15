#include "diagnostic_methods.hpp"

#include "support_methods.hpp"

#include <cstdio>
#include <array>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto dimWhite = "\x1b[[\x1b[0;37m| \b \b \b \b]";
        constexpr auto brightWhite = "\x1b[[\x1b[1;37m| \b \b \b \b]";
        constexpr auto darkGray = "\x1b[[\x1b[1;30m| \b \b \b \b]";

        template <typename Record>
        void display_definition_list(bool namesOnly, RecordTable table, int limit, RecordDatabase &database,
                                     BufferedGameOutput &output)
        {
            Record record{};
            int count = 0;
            database.dfaSetBlk(table);
            output.append(clearWhite);
            bool found = database.dfaQuery(nullptr, 0, 0, 0x3e);
            while (found && count < limit)
            {
                ++count;
                const auto position = database.dfaAbs();
                database.dfaGetAbsLock(&record, position, 0, 0);
                // Native prf boundaries: names-only is prf(dimWhite) then prf("%s\r");
                // the numbered form is one prf("%s[%s%d%s]%s  %s\r") (one space from 10).
                if (namesOnly)
                {
                    output.append(dimWhite);
                    output.append(std::string(record.name) + "\r");
                }
                else
                {
                    std::string line = darkGray;
                    line += "[";
                    line += brightWhite;
                    line += std::to_string(record.number);
                    line += darkGray;
                    line += "]";
                    line += dimWhite;
                    line += record.number < 10 ? "  " : " ";
                    line += record.name;
                    line += "\r";
                    output.append(line);
                }
                output.tell_user(output.currentUser());
                found = database.dfaQueryNextPosition(0x38);
            }
            database.dfaRstBlk();
        }

        std::string_view item_type_name(std::uint16_t type)
        {
            static constexpr std::array<std::string_view, 12> names{
                "Armour", "Weapon", "Shield", "Projectile", "Special", "Food",
                "Drink",  "Light",  "Key",    "Container",  "Scroll",  "General",
            };
            return type < names.size() ? names[type] : std::string_view{"Unknown"};
        }

        std::string_view generator_group_name(std::uint16_t group)
        {
            static constexpr std::array<std::string_view, 39> names{
                "Lair",     "Wanderer", "NPC",      "Living",   "Random",   "Guard",    "Group 1",  "Group 2",
                "Group 3",  "Group 4",  "Group 5",  "Group 6",  "Group 7",  "Group 8",  "Group 9",  "Group 10",
                "Group 11", "Group 12", "Group 13", "Group 14", "Group 15", "Group 16", "Group 17", "Group 18",
                "Group 19", "Group 20", "Group 21", "Group 22", "Group 23", "Group 24", "Group 25", "Group 26",
                "Group 27", "Group 28", "Group 29", "Group 30", "Arena",    "Angel",    "Quest",
            };
            return group < names.size() ? names[group] : std::string_view{"Unknown"};
        }

        // Native printf uses signed DWORDs for IDs/counts, with unsigned scan bounds.
        std::int32_t diagnostic_signed_dword(std::uint32_t value)
        {
            return static_cast<std::int32_t>(value <= 0x7fffffffu ? static_cast<std::int64_t>(value)
                                                                  : static_cast<std::int64_t>(value) - 0x100000000LL);
        }

        // The room record stores this value as minutes since midnight. The native
        // helper at 0046c3ef converts it to the DOS packed-time accepted by nctime.
        std::uint16_t pack_room_kill_time(std::uint16_t minutes)
        {
            const auto hour = static_cast<std::uint16_t>(minutes / 60u);
            const auto minute = static_cast<std::uint16_t>(minutes % 60u);
            return static_cast<std::uint16_t>((hour << 11u) + (minute << 5u));
        }

    } // namespace

    // 0042635d.
    void monster_update_room_users_stats(PlayerRecords &players, StatRefreshRuntime &runtime)
    {
        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, runtime))
            {
                continue;
            }
            const auto *player = players.get_player(user);
            if (player && (player->flagsAt7C8 & 0x10) != 0)
            {
                runtime.calculateSecondaryStats(user, 2);
            }
        }
    }

    // 0043fb9d.
    void update_room_users_stats(const SpellRecord *spell, int sourceUser, PlayerRecords &players,
                                 StatRefreshRuntime &runtime)
    {
        const auto *source = players.get_player(sourceUser);
        if (!source || !spell)
        {
            return;
        }

        for (int candidateUser = 0; candidateUser < runtime.terminalCount(); ++candidateUser)
        {
            if (!is_active_game_user(candidateUser, runtime))
            {
                continue;
            }
            const auto *candidate = players.get_player(candidateUser);
            if (!candidate)
            {
                continue;
            }
            std::uint8_t relationship = 0;
            if (runtime.isValidTarget(spell, *source, *candidate, sourceUser, candidateUser, relationship) &&
                (candidate->flagsAt7C8 & 0x10) != 0)
            {
                runtime.calculateSecondaryStats(candidateUser, 2);
            }
        }
    }

    // 0043562e.
    void display_list_of_all_active_monsters(std::uint32_t firstNumber, std::uint32_t maximumToDisplay,
                                             MonsterRecords &monsters, RecordDatabase &database,
                                             BufferedGameOutput &output)
    {
        std::uint32_t displayed = 0;
        const auto last = get_last_active_monster_number(database);
        for (auto number = firstNumber; displayed < maximumToDisplay && number <= last; ++number)
        {
            const auto *monster = monsters.get_monster_data(number);
            if (monster)
            {
                ++displayed;
                char line[160]{};
                std::snprintf(line, sizeof line, "%5d) %.30s [%u/%u] {%.30s}\r", diagnostic_signed_dword(number),
                              monster->name, monster->roomNumber, monster->mapNumber, monster->ownerName);
                output.append(line);
                output.tell_user(output.currentUser());
            }
            if (number == std::numeric_limits<std::uint32_t>::max())
            {
                break;
            }
        }
        if (displayed >= maximumToDisplay)
        {
            output.append("At least ");
        }
        char summary[80]{};
        std::snprintf(summary, sizeof summary, "%d Active Monsters in the game.\r", diagnostic_signed_dword(displayed));
        output.append(summary);
        output.tell_user(output.currentUser());
    }

    // 004356d7.
    void display_list_of_all_known_monsters(MonsterRecords &monsters, RecordDatabase &database,
                                            KnownMonsterCatalogOutput &output)
    {
        const auto last = get_last_known_monster_number(database);
        for (std::uint32_t number = 1; number <= last; ++number)
        {
            const auto *monster = monsters.get_known_monster_data(number);
            if (monster)
            {
                // Native stages these scalar arguments and the name pointer
                // before SPR; only the pointed-to name bytes remain live afterward.
                const int generation = monster->generationAt5C;
                const auto level = diagnostic_signed_dword(monster->levelAt58);
                const char *const name = monster->name;
                const auto numberText = output.sprUnsignedLong(monster->number);
                char line[128]{};
                std::snprintf(line, sizeof line, "%6.6s %30.30s - Lvl %d Gen# %d\r", numberText.c_str(), name, level,
                              generation);
                output.append(line);
                output.tell_user(output.currentUser());
            }
            // Native unsigned increment wraps at UINT32_MAX and does not return
            // when the cached last key is UINT32_MAX.
        }
    }

    // 00435737.
    void display_list_of_all_spells(SpellRecords &spells, RecordDatabase &database, BufferedGameOutput &output)
    {
        const auto last = get_last_spell_number(database);
        for (std::uint32_t number = 1; number <= last; ++number)
        {
            const auto *spell = spells.get_spell_data(number);
            if (!spell)
            {
                continue;
            }
            output.appendStringCarriageReturn(spell->name);
            output.tell_user(output.currentUser());
        }
    }

    // 00434beb.
    void display_class_list(bool namesOnly, RecordDatabase &database, BufferedGameOutput &output)
    {
        display_definition_list<ClassRecord>(namesOnly, RecordTable::profession, 100, database, output);
    }

    // 00434d24.
    void display_race_list(bool namesOnly, RecordDatabase &database, BufferedGameOutput &output)
    {
        display_definition_list<RaceRecord>(namesOnly, RecordTable::race, 200, database, output);
    }

    // 00435529.
    void display_list_of_all_items(ItemRecords &items, RecordDatabase &database, ItemListRuntime &runtime)
    {
        runtime.diagnosticLine("starting display_list_of_all_items(VOID)\n");
        database.dfaSetBlk(RecordTable::item);
        const auto last = get_last_item_number(database);
        for (std::uint32_t number = 1; number <= last; ++number)
        {
            const auto *item = items.get_item_data(number);
            if (item)
            {
                char line[200]{};
                const auto type = item_type_name(item->typeAt2F4);
                std::snprintf(line, sizeof line, "%u: %-11.11s - %s\n", number, type.data(), item->name);
                runtime.diagnosticLine(line);
                std::snprintf(line, sizeof line, "%u: %-11.11s - %s\r", number, type.data(), item->name);
                runtime.append(line);
                runtime.tell_user(runtime.currentUser());
                runtime.clrprf();
            }
            if (number == std::numeric_limits<std::uint32_t>::max())
            {
                break;
            }
        }
        runtime.diagnosticLine("Just before dfaRstBlk();\n");
        runtime.append("Just before dfaRstBlk();\r");
        runtime.tell_user(runtime.currentUser());
        database.dfaRstBlk();
        runtime.diagnosticLine("Just after dfaRstBlk();\n");
        runtime.append("Just after dfaRstBlk();\r");
        runtime.tell_user(runtime.currentUser());
    }

    // 0043c524. This is the sysop/debug view of one room record. The two sends are
    // deliberate: the summary is flushed and cleared before the inventory lists,
    // then the function always performs the native final send.
    void display_debug_room_stats(std::uint32_t roomNumber, std::uint32_t mapNumber, int user,
                                  DebugRoomRuntime &runtime)
    {
        const auto *player = runtime.get_player(user);
        if (!player)
        {
            runtime.append("User error!\r");
            runtime.tell_user(user);
            return;
        }

        if (mapNumber == 0)
        {
            mapNumber = player->mapNumber;
        }
        if (roomNumber == 0)
        {
            roomNumber = player->roomNumber;
        }
        auto *room = runtime.get_room_data(roomNumber, mapNumber);
        if (!room)
        {
            runtime.append("Room error\r");
            runtime.tell_user(user);
            return;
        }

        runtime.append("Room " + std::to_string(room->roomNumber) + "  Map: " + std::to_string(room->mapNumber) + "\r");
        runtime.append("This room as Area: Max: " + std::to_string(room->areaMaximumAt5BE) +
                       "  Current: " + std::to_string(room->areaRecoveryStateAt5C0) + "\r");
        // One native prf; the group name is an unbounded table lookup natively (the table ends at index 38).
        runtime.append("Min: " + std::to_string(room->generatorArgumentAt462) +
                       " Max: " + std::to_string(room->levelOrGeneratorMaximumAt464) +
                       " Group: " + std::string(generator_group_name(room->generatorOwnerAt560)) +
                       " by Number: " + std::to_string(static_cast<std::int32_t>(room->generatorMonsterAt468)) + "\r");
        runtime.append("Room Max: " + std::to_string(static_cast<unsigned char>(room->maximumRegenerationAt55C)) +
                       "  Current: " + std::to_string(room->regenerationCountAt606) +
                       "  Last Killed: " + runtime.formatTime(pack_room_kill_time(room->lastKilledMinutesAt562)) +
                       " Delay: " + std::to_string(room->regenerationDelayAt5BC) + "\r");

        if (room->areaRecoveryRoomAt5C4 == 0)
        {
            runtime.append("No controlling room.\r");
        }
        else
        {
            runtime.append("Controlling Room: " + std::to_string(room->areaRecoveryRoomAt5C4) + "\r");
            if (const auto *controller = runtime.get_room_data(room->areaRecoveryRoomAt5C4, room->mapNumber))
            {
                runtime.append("Current Area: Max: " + std::to_string(controller->areaMaximumAt5BE) +
                               "  Current: " + std::to_string(controller->areaRecoveryStateAt5C0) + "\r");
            }
        }

        if (room->entryMonsterAt5C8 != 0)
        {
            if (const auto *monster = runtime.get_known_monster_data(room->entryMonsterAt5C8))
            {
                char line[160]{};
                std::snprintf(line, sizeof line, "Specific Monster: %d-%.30s [%u/%u]",
                              static_cast<std::int32_t>(room->entryMonsterAt5C8), monster->name, monster->activeAtA8,
                              monster->gameLimitAtA6);
                runtime.append(line);
                const auto killedTime = runtime.formatTime(monster->timeKilledAtB6);
                const auto killedDate = runtime.formatDate(monster->dateKilledAtB4);
                runtime.append("Last Killed: " + killedDate + " " + killedTime +
                               " (RG: " + std::to_string(monster->regenerationGroupAtB2) + ")\r");
            }
        }
        if ((room->flagsAt564 & 0x01u) != 0)
        {
            runtime.append("Protected\r");
        }
        if ((room->flagsAt564 & 0x02u) != 0)
        {
            runtime.append("Patrollable\r");
        }
        if ((room->flagsAt564 & 0x40u) != 0)
        {
            runtime.append("Ganghouse\r");
        }
        if ((room->flagsAt564 & 0x08u) != 0)
        {
            runtime.append("Specific Monster is Alive\r");
        }
        runtime.tell_user(user);
        runtime.clrprf();

        bool any = false;
        runtime.append("Monsters: ");
        for (const auto number : room->monsterIds)
        {
            if (number == 0)
            {
                continue;
            }
            any = true;
            runtime.append(std::to_string(number) + " ");
        }
        runtime.append(any ? "\r" : "None\r");

        any = false;
        runtime.append("Items: ");
        for (std::size_t i = 0; i < std::size(room->visibleItemIdsAt470); ++i)
        {
            if (room->visibleItemIdsAt470[i] == 0)
            {
                continue;
            }
            any = true;
            runtime.append(std::to_string(static_cast<std::int32_t>(room->visibleItemIdsAt470[i])) + "(" +
                           std::to_string(room->visibleItemDuplicatesAt574[i]) + ") ");
        }
        runtime.append(any ? "\r" : "None\r");

        any = false;
        runtime.append("Hidden items: ");
        for (std::size_t i = 0; i < std::size(room->hiddenItemIdsAt4D8); ++i)
        {
            if (room->hiddenItemIdsAt4D8[i] == 0)
            {
                continue;
            }
            any = true;
            runtime.append(std::to_string(static_cast<std::int32_t>(room->hiddenItemIdsAt4D8[i])) + "(" +
                           std::to_string(room->hiddenItemDuplicatesAt596[i]) + ") ");
        }
        runtime.append(any ? "\r" : "None\r");

        any = false;
        for (const auto item : room->placedItemIdsAt5CC)
        {
            if (item == 0)
            {
                continue;
            }
            if (!any)
            {
                runtime.append("Placed items: ");
            }
            any = true;
            runtime.append(std::to_string(static_cast<std::int32_t>(item)) + " ");
        }
        if (any)
        {
            runtime.append("\r");
        }

        if (room->shopIdAt440 != 0)
        {
            const auto *shop = runtime.get_shop_data(room->shopIdAt440);
            if (shop && static_cast<std::uint16_t>(shop->typeAtCC) < 11u)
            {
                runtime.displayAllRestockingRequired(room->shopIdAt440);
            }
        }
        runtime.tell_user(user);
    }

    // 00434f4d: format is "%s\r", followed by tell_user and an explicit clear.
    void send_output_line(const char *text, BufferedGameOutput &output)
    {
        output.appendStringCarriageReturn(text);
        output.tell_user(output.currentUser());
        output.clrprf();
    }

} // namespace wccmmud
