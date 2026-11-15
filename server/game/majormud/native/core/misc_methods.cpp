#include "misc_methods.hpp"
#include "record_caches.hpp"

#include <algorithm>
#include <cstddef>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <sstream>

namespace wccmmud
{

    // 00434447: a one-byte RET body.
    void display_next_topten_gang()
    {
    }

    // The original callers supply five/two/two DWORD arguments, respectively;
    // each native body clears the entire EAX register before returning.
    std::uint32_t monster_rob_user(MonsterRecord *, const KnownMonsterRecord *, int, int, PlayerRecord *)
    {
        return 0;
    } // 004295bd

    std::uint32_t cmd_killblow(PlayerRecord *, std::uint32_t)
    {
        return 0;
    } // 00451673

    std::uint32_t cmd_tame(PlayerRecord *, std::uint32_t)
    {
        return 0;
    } // 004528e3

    bool cmd_mesmerize(const PlayerRecord *)
    {
        return false;
    } // 004528ea

    bool cmd_identity(const PlayerRecord *)
    {
        return false;
    } // 004541ea

    bool cmd_guard(const PlayerRecord *)
    {
        return false;
    } // 00454630

    bool cmd_borrow(const PlayerRecord *)
    {
        return false;
    } // 00468895

    bool cmd_repay(const PlayerRecord *)
    {
        return false;
    } // 004688a6

    bool demo_keyword_hook()
    {
        return false;
    } // 0040b190

    void menu_option_r_stub()
    {
    } // 0046b810

    void menu_option_p_stub()
    {
    } // 0046b811

    bool inactive_key_gate()
    {
        return false;
    } // 004050fd

    // 0045fb43 copies the terminating NUL of "\bDone Checking Users\r" into the
    // shared status buffer. Only byte zero changes; the raw tail is preserved.
    void clear_user_item_cross_reference_status(char *status)
    {
        status[0] = '\0';
    }

    // 0044b220: preserve the lookup and its cache/statistics side effects.
    bool use_spell_target(const void *, int, std::uint32_t spellId, SpellRecords &spells)
    {
        (void)spells.get_spell_data(spellId);
        return false;
    }

    // 0040115c: bit zero is set before the optional callback.
    void majormud_syscyc(SystemCycleState &state)
    {
        state.flags |= 1;
        if (state.callback)
        {
            state.callback();
        }
    }

    // 0046c3b8 / 0046c3ef: convert between DOS/Btrieve packed time and minutes.
    std::uint16_t packed_time_to_minutes(std::uint16_t packedTime)
    {
        return static_cast<std::uint16_t>((packedTime >> 11) * 60 + ((packedTime & 0x07ff) >> 5));
    }

    std::uint16_t minutes_to_packed_time(std::uint16_t minutes)
    {
        const auto hours = static_cast<std::uint16_t>(minutes / 60);
        const auto remaining = static_cast<std::uint16_t>(minutes - hours * 60);
        return static_cast<std::uint16_t>((hours << 11) + (remaining << 5));
    }

    bool database_update_required()
    {
        return false;
    } // 0046cc40

    // 0040aac5.
    bool wccknows_file_exists()
    {
        std::error_code error;
        return std::filesystem::exists("wccknows.sys", error);
    }

    // 0046e48c.
    void register_wccmmud_agent(AgentRegistrar &registrar)
    {
        registrar.registerAgent("WCCMMUD");
    }

    // 00401a62. msgscan is attempted only when the catalog file exists.
    void detect_subbbs_support(bool &supported, HostMessageCatalog &catalog, TextPrimitives &text, const char *path)
    {
        std::error_code error;
        if (!std::filesystem::exists(path, error))
        {
            return;
        }
        const auto *value = catalog.scan(path, "SUBBBS");
        if (value && text.sameas(value, "NO") == 0)
        {
            supported = true;
        }
    }

    // 0044ce4d / 0044ce6d. The native row stride is 0x528 = 15 * 0x58.
    MapCell &map_cell(MapGrid &grid, std::uint8_t row, std::uint8_t column)
    {
        return grid[row][column];
    }

    bool clear_map_grid(MapGrid &grid)
    {
        for (auto &row : grid)
        {
            for (auto &cell : row)
            {
                cell = {};
            }
        }
        return true;
    }

    namespace
    {
        bool hiddenMapExit(std::uint16_t type)
        {
            return type == 1 || type == 3 || type == 6 || type == 9 || type == 16;
        }

        char mapRoomTypeMarker(std::uint16_t type)
        {
            switch (type)
            {
            case 1:
                return 'S';
            case 2:
                return 'A';
            case 3:
                return 'L';
            case 4:
                return 'H';
            case 5:
                return 'C';
            default:
                return '*';
            }
        }
    } // namespace

    // 0044ceb7. Exit indices are the native compass order used by printmap:
    // north, south, east, west, northeast, northwest, southeast, southwest.
    void process_room(std::uint32_t roomNumber, int column, int row, MapTraversalState &state, RoomRecords &rooms)
    {
        ++state.recursionDepth;
        if (state.recursionDepth > 9 || column < 0 || row < 0 || column >= 8 || row >= 15)
        {
            --state.recursionDepth;
            return;
        }

        auto &cell = map_cell(state.grid, static_cast<std::uint8_t>(column), static_cast<std::uint8_t>(row));
        if (cell.roomNumber != 0 || roomNumber == 0)
        {
            --state.recursionDepth;
            return;
        }

        auto *room = rooms.get_room_data(roomNumber, state.mapNumber);
        if (room)
        {
            cell.roomNumber = room->roomNumber;
            for (std::size_t exit = 0; exit < cell.exitRooms.size(); ++exit)
            {
                const auto type = room->exitTypes[exit];
                const bool visible = type != 12 && (state.includeHiddenExits || !hiddenMapExit(type));
                cell.exitRooms[exit] = visible ? room->exitRooms[exit] : 0;
                cell.exitTypes[exit] = visible ? type : 0;
            }
            cell.roomTypeMarker = mapRoomTypeMarker(room->roomType);

            if (cell.exitTypes[0] != 12)
            {
                process_room(cell.exitRooms[0], column, row - 1, state, rooms);
            }
            if (cell.exitTypes[4] != 12)
            {
                process_room(cell.exitRooms[4], column + 1, row - 1, state, rooms);
            }
            if (cell.exitTypes[2] != 12)
            {
                process_room(cell.exitRooms[2], column + 1, row, state, rooms);
            }
            if (cell.exitTypes[6] != 12)
            {
                process_room(cell.exitRooms[6], column + 1, row + 1, state, rooms);
            }
            if (cell.exitTypes[1] != 12)
            {
                process_room(cell.exitRooms[1], column, row + 1, state, rooms);
            }
            if (cell.exitTypes[7] != 12)
            {
                process_room(cell.exitRooms[7], column - 1, row + 1, state, rooms);
            }
            if (cell.exitTypes[3] != 12)
            {
                process_room(cell.exitRooms[3], column - 1, row, state, rooms);
            }
            if (cell.exitTypes[5] != 12)
            {
                process_room(cell.exitRooms[5], column - 1, row - 1, state, rooms);
            }
        }
        --state.recursionDepth;
    }

    namespace
    {
        char connector(bool present, char glyph)
        {
            return present ? glyph : ' ';
        }

        void appendMapTriple(MapPrintRuntime &runtime, bool spaced, char left, char middle, char right)
        {
            std::string line;
            if (spaced)
            {
                line = {left, ' ', ' ', ' ', middle, ' ', ' ', ' ', right, ' '};
            }
            else
            {
                line = {left, middle, right};
            }
            runtime.append(line);
        }
    } // namespace

    // 0044d13a. The third argument is present in the exported ABI and supplied by
    // the only native caller, but the function never reads it.
    void printmap(std::uint32_t roomNumber, std::uint32_t mapNumber, const char *, bool showRoomNumbers,
                  std::int8_t width, std::int8_t height, MapTraversalState &state, RoomRecords &rooms,
                  MapPrintRuntime &runtime)
    {
        if (width == 0 || width > 8)
        {
            width = 8;
        }
        if (height == 0 || height > 15)
        {
            height = 15;
        }
        const int centerColumn = static_cast<int>(width) / 2;
        const int centerRow = static_cast<int>(height) / 2;

        runtime.beginMapOutputBlock();
        if (!clear_map_grid(state.grid))
        {
            runtime.endMapOutputBlock();
            return;
        }
        state.mapNumber = mapNumber;
        if (state.recursionDepth != 0)
        {
            runtime.append("Hmmm.. an error in the recursion!\r");
            runtime.tell_user(runtime.currentUser());
        }
        state.recursionDepth = 0;
        process_room(roomNumber, centerColumn, centerRow, state, rooms);

        for (int row = 0; row < height; ++row)
        {
            for (int column = 0; column < width; ++column)
            {
                const auto &cell =
                    map_cell(state.grid, static_cast<std::uint8_t>(column), static_cast<std::uint8_t>(row));
                appendMapTriple(runtime, showRoomNumbers, connector(cell.exitRooms[5] != 0, '\\'),
                                connector(cell.exitRooms[0] != 0, '|'), connector(cell.exitRooms[4] != 0, '/'));
            }
            runtime.append("\n");

            for (int column = 0; column < width; ++column)
            {
                const auto &cell =
                    map_cell(state.grid, static_cast<std::uint8_t>(column), static_cast<std::uint8_t>(row));
                if (cell.roomNumber == 0)
                {
                    runtime.append(showRoomNumbers ? "          " : "   ");
                    continue;
                }
                const char west = connector(cell.exitRooms[3] != 0, '-');
                const char east = connector(cell.exitRooms[2] != 0, '-');
                if (showRoomNumbers)
                {
                    std::ostringstream text;
                    // Native %d prints the 32-bit room number as signed.
                    text << west << '>' << std::left << std::setw(5) << static_cast<std::int32_t>(cell.roomNumber)
                         << '<' << east << ' ';
                    runtime.append(text.str());
                }
                else
                {
                    const char marker = column == centerColumn && row == centerRow ? 'X' : cell.roomTypeMarker;
                    appendMapTriple(runtime, false, west, marker, east);
                }
            }
            runtime.append("\n");

            for (int column = 0; column < width; ++column)
            {
                const auto &cell =
                    map_cell(state.grid, static_cast<std::uint8_t>(column), static_cast<std::uint8_t>(row));
                appendMapTriple(runtime, showRoomNumbers, connector(cell.exitRooms[7] != 0, '/'),
                                connector(cell.exitRooms[1] != 0, '|'), connector(cell.exitRooms[6] != 0, '\\'));
            }
            runtime.append("\n");
        }
        runtime.tell_user(runtime.currentUser());
        runtime.endMapOutputBlock();
    }

    // 004172a7: shared mode flags remain set during the reentrant movement call.
    bool drag_user(int user, int draggingUser, std::uint32_t destination, MovementModeState &state,
                   MovementRuntime &runtime)
    {
        state.dragging = true;
        state.draggingUser = draggingUser;
        const bool moved = runtime.move_user(user, destination, 2);
        state.dragging = false;
        state.draggingUser = -1;
        return moved;
    }

    // 004172dc.
    bool sneak(int user, std::uint32_t destination, MovementModeState &state, MovementRuntime &runtime)
    {
        state.sneaking = true;
        const bool moved = runtime.move_user(user, destination, 1);
        state.sneaking = false;
        return moved;
    }

    // 0042fab0: no output at all when recovery mode is clear.
    void display_recovery_mode_status(bool recoveryMode, int currentUser, BufferedGameOutput &output)
    {
        if (!recoveryMode)
        {
            return;
        }
        output.append("Please note: Recovery mode in progress.  Some monsters may not regenerate.\r");
        output.tell_user(currentUser);
    }

    // 00423e52: the imported nterms is read at every loop test and before each draw.
    void shuffle_mappings(const std::function<int()> &readTerminalCount, std::vector<std::uint8_t> &mappings,
                          RandomSource &random)
    {
        for (int index = 0; index < readTerminalCount(); ++index)
        {
            if (mappings.size() <= static_cast<std::size_t>(index))
            {
                mappings.resize(static_cast<std::size_t>(index) + 1);
            }
            mappings[static_cast<std::size_t>(index)] = static_cast<std::uint8_t>(index);
        }
        for (int index = 0; index < readTerminalCount(); ++index)
        {
            const int firstBound = readTerminalCount();
            const auto first = static_cast<std::size_t>(random.genrdn(0, firstBound));
            const int secondBound = readTerminalCount();
            const auto second = static_cast<std::size_t>(random.genrdn(0, secondBound));
            const auto needed = static_cast<std::size_t>(std::max(firstBound, secondBound));
            if (mappings.size() < needed)
            {
                mappings.resize(needed);
            }
            std::swap(mappings.at(first), mappings.at(second));
        }
    }

    void shuffle_mappings(int terminalCount, std::vector<std::uint8_t> &mappings, RandomSource &random)
    {
        shuffle_mappings([terminalCount] { return terminalCount; }, mappings, random);
    }

    // 0046e2cf: select the player table and restore the previous block on both
    // query outcomes. The query result means the named record exists.
    void DatabasePlayerIndex::selectPlayerTable()
    {
        database_.dfaSetBlk(RecordTable::player);
    }

    bool DatabasePlayerIndex::queryName(const char *name, int keyNumber, int operation)
    {
        return database_.dfaQuery(name, 30, keyNumber, operation);
    }

    void DatabasePlayerIndex::restoreBlock()
    {
        database_.dfaRstBlk();
    }

    bool find_player(const char *name, PlayerIndex &players)
    {
        players.selectPlayerTable();
        const bool found = players.queryName(name, 1, 0x37);
        players.restoreBlock();
        return found;
    }

    // 00416ca2. The supplied buffer is mutated before either lookup: truncate to
    // ten bytes and uppercase only its first byte.
    bool rename_player_if_available(int user, char *requestedName, PlayerRecords &players, PlayerIndex &index)
    {
        auto *player = players.get_player(user);
        if (std::strlen(requestedName) > 10)
        {
            requestedName[10] = '\0';
        }
        requestedName[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(requestedName[0])));
        if (!player || find_player(requestedName, index))
        {
            return false;
        }
        std::strcpy(player->name, requestedName);
        return true;
    }

    // 0045e61d: clear the automatic-update byte only when a handle was open.
    // The current key at 0048be14 is not changed by this function.
    void close_update_db(UpdateDatabaseState &state, UpdateDatabaseRuntime &runtime)
    {
        if (state.handle == 0)
        {
            return;
        }
        runtime.close(state.handle);
        state.handle = 0;
        state.automatic = 0;
    }

    // 00413624: restore the game module and command substate before prompting.
    void end_listing(ListingRuntime &runtime)
    {
        auto &user = runtime.currentUserView();
        user.moduleAt18 = runtime.gameModule();
        user.substateAt1C = 0x82;
        runtime.prf_prompt(runtime.currentUser());
    }

} // namespace wccmmud
