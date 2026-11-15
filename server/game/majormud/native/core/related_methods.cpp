#include "related_methods.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iterator>
#include <limits>
#include <new>
#include <string>

namespace wccmmud
{

    // 0041e5d1. The final slot is repeatedly overwritten after overflow, matching
    // the DLL's clamp-to-59 behavior after reporting each excess Kai spell.
    void build_kai_power_cache(KaiPowerCache &cache, SpellRecords &spells, RecordDatabase &database)
    {
        const auto last = get_last_spell_number(database);
        cache.fill(0);
        std::size_t destination = 0;
        for (std::uint32_t number = 0; number <= last; ++number)
        {
            const auto *spell = spells.get_spell_data(number);
            if (!spell || spell->requiredMagicType != 5)
            {
                continue;
            }
            cache[destination] = number;
            ++destination;
            if (destination >= cache.size())
            {
                destination = cache.size() - 1;
                database.internal_error("kai power cache too small", -1);
            }
        }
    }

    // 0041e633. The original scans every cache slot, including zero entries, and
    // emits the heading only when add_spell_to_spellbook first reports success.
    void update_kai_powers(int user, const KaiPowerCache &cache, PlayerRecords &players, SpellRecords &spells,
                           BufferedGameOutput &output)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }

        bool first = true;
        for (const auto number : cache)
        {
            const auto *spell = spells.get_spell_data(number);
            if (!spell || spell->requiredMagicType != 5 || spell->requiredLevel > player->level)
            {
                continue;
            }
            if (!add_spell_to_spellbook(user, spell->number, players))
            {
                continue;
            }

            if (first)
            {
                first = false;
                output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                              "\x1b[[\x1b[0;35m| \b \b \b \b]");
                output.append("You learn the following Kai abilities:\r");
            }
            output.append("\x1b[[\x1b[36m| \b \b \b]");
            output.append(spell->name);
            output.append("\r");
            output.tell_user(user);
        }
    }

    // 0041d95d. History slot zero is the room reached after leaving the room in
    // slot one, so the matching exit points at history[index - 1].
    int dir_player_travelling_coord(int user, std::uint32_t room, std::uint32_t map, PlayerRecords &players,
                                    RoomRecords &rooms)
    {
        const auto *player = players.get_player(user);
        if (!player || room == player->roomNumber)
        {
            return -1;
        }
        for (std::size_t history = 1; history < 20; ++history)
        {
            if (player->previousRooms[history] != room || player->previousMaps[history] != map)
            {
                continue;
            }
            const auto *roomRecord = rooms.get_room_data(room, map);
            if (!roomRecord)
            {
                continue;
            }
            for (int exit = 0; exit < 10; ++exit)
            {
                if (roomRecord->exitRooms[exit] != 0 &&
                    roomRecord->exitRooms[exit] == player->previousRooms[history - 1])
                {
                    return exit;
                }
            }
        }
        return -1;
    }

    // 0041d9ee. Exit type 12 is explicitly hidden from this player-to-player
    // variant even when it leads to the correct next history room.
    int direction_player_travelling(int trackedUser, int viewerUser, PlayerRecords &players, RoomRecords &rooms)
    {
        const auto *tracked = players.get_player(trackedUser);
        const auto *viewer = players.get_player(viewerUser);
        if (!tracked || !viewer || tracked->roomNumber == viewer->roomNumber)
        {
            return -1;
        }
        for (std::size_t history = 1; history < 20; ++history)
        {
            if (tracked->previousRooms[history] != viewer->roomNumber ||
                tracked->previousMaps[history] != viewer->mapNumber)
            {
                continue;
            }
            const auto *roomRecord = rooms.get_room_data(viewer->roomNumber, viewer->mapNumber);
            if (!roomRecord)
            {
                continue;
            }
            for (int exit = 0; exit < 10; ++exit)
            {
                if (roomRecord->exitRooms[exit] != 0 &&
                    roomRecord->exitRooms[exit] == tracked->previousRooms[history - 1] &&
                    roomRecord->exitTypes[exit] != 12)
                {
                    return exit;
                }
            }
        }
        return -1;
    }

    // 0041dbfb. Active monsters retain ten room numbers but no parallel map
    // history; the caller supplies the map used to resolve a matching room.
    int dir_monster_travelling_coord(std::uint32_t monsterNumber, std::uint32_t room, std::uint32_t map,
                                     MonsterRecords &monsters, RoomRecords &rooms)
    {
        const auto *monster = monsters.get_monster_data(monsterNumber);
        if (!monster || monster->roomNumber == room)
        {
            return -1;
        }
        for (std::size_t history = 1; history < 10; ++history)
        {
            if (monster->previousRoomsAt38[history] != room)
            {
                continue;
            }
            const auto *roomRecord = rooms.get_room_data(room, map);
            if (!roomRecord)
            {
                continue;
            }
            for (int exit = 0; exit < 10; ++exit)
            {
                if (roomRecord->exitRooms[exit] != 0 &&
                    roomRecord->exitRooms[exit] == monster->previousRoomsAt38[history - 1])
                {
                    return exit;
                }
            }
        }
        return -1;
    }

    // 0041fc96. This short body only enforces the lifestyle restriction; the
    // surrounding command handler performs selection and any actual robbery.
    void rob_monster(std::uint32_t monsterNumber, bool itemSelected, const bool &restrictedLifestyleEnabled,
                     PlayerRecords &players, MonsterRecords &monsters, BufferedGameOutput &output)
    {
        const auto user = output.currentUser();
        const auto *player = players.get_player(user);
        const auto *monster = monsters.get_monster_data(monsterNumber);
        if (player && monster && itemSelected && player->robberyRestrictionAt544 == -10 && restrictedLifestyleEnabled)
        {
            output.append("You have chosen a way of life which prevents this action.\r");
            output.tell_user(output.currentUser());
        }
    }

    // 00423f84. The original list is a LIFO insertion list consumed from its tail,
    // which is a FIFO queue of released IDs. In the singleton branch it passes
    // NULL to galfree, retaining the old node and its stale tail reference.
    std::uint32_t get_unique_active_monster_number(UniqueMonsterNumberState &state, RecordDatabase &database,
                                                   UniqueMonsterNumberMemory &memory)
    {
        if (state.lastIssued == 0)
        {
            state.lastIssued = get_last_active_monster_number(database);
        }
        if (state.releasedNumbers.empty())
        {
            ++state.databaseAllocations;
            return ++state.lastIssued;
        }
        ++state.recycledAllocations;
        const auto number = state.releasedNumbers.back();
        if (state.releasedNumbers.size() == 1)
        {
            state.orphanedSingleNodes.push_back({number, 0, 0});
            state.staleTailNumber = number;
            state.releasedNumbers.pop_back();
            memory.galfree(0); // Native bug: clear head, retain node/tail, free NULL.
        }
        else
        {
            const auto token = reinterpret_cast<std::uintptr_t>(&state.releasedNumbers.back());
            state.releasedNumbers.pop_back();
            memory.galfree(token);
        }
        return number;
    }

    std::uint32_t get_unique_active_monster_number(UniqueMonsterNumberState &state, RecordDatabase &database)
    {
        class OwnedContainerMemory final : public UniqueMonsterNumberMemory
        {
            public:
                // The deque pop performs owned-storage removal. The integer token
                // must not be passed to a raw allocator; singleton NULL retains its
                // separate owned orphan just as the native service leaves it alive.
                void galfree(std::uintptr_t) override
                {
                }
        } memory;

        return get_unique_active_monster_number(state, database, memory);
    }

    // 00429d81. Missing database numbers are prepended in ascending scan order;
    // get_unique_active_monster_number consumes the deque from the back, therefore
    // returning the lowest reusable number first.
    int build_active_monster_number_list(UniqueMonsterNumberState &state, std::uint32_t maximumNumber,
                                         RecordDatabase &database)
    {
        MonsterRecord scratch{};
        std::uint32_t available = 0;
        database.dfaSetBlk(RecordTable::monster);
        try
        {
            for (std::uint32_t number = 1; number < maximumNumber; ++number)
            {
                const bool exists = database.dfaAcqLock(&scratch, sizeof scratch, &number, sizeof number, 0, 5, 0);
                if (!exists && number != 0xffffu)
                {
                    if (state.releasedNumbers.empty())
                    {
                        state.staleTailNumber.reset();
                    }
                    state.releasedNumbers.push_front(number);
                    ++available;
                }
            }
        }
        catch (const std::bad_alloc &)
        {
            database.dfaRstBlk();
            return 1;
        }
        database.shocst("MajorMUD", "Built active list (" + std::to_string(available) + ")");
        database.dfaRstBlk();
        return 0;
    }

    // 0046e7cc.
    bool match_wildcard_alternative(const char *pattern, const char *input)
    {
        bool wildcardSeen = false;
        for (;;)
        {
            if (*pattern == '\0' || *pattern == '|' || *input == '\0')
            {
                if (*input != '\0')
                {
                    return false;
                }
                return wildcardSeen || *pattern == '\0' || *pattern == '|' || *pattern == '*';
            }
            if (*pattern == '*')
            {
                wildcardSeen = true;
                ++pattern;
                continue;
            }
            if (wildcardSeen && *input == ' ')
            {
                while (*pattern != '\0' && *pattern != '|' && *pattern != ' ')
                {
                    ++pattern;
                }
                if (*pattern == ' ')
                {
                    ++pattern;
                }
                ++input;
                continue;
            }
            const auto patternCharacter = std::toupper(static_cast<unsigned char>(*pattern));
            const auto inputCharacter = std::toupper(static_cast<unsigned char>(*input));
            if (patternCharacter != inputCharacter)
            {
                return false;
            }
            ++pattern;
            ++input;
        }
    }

    // 0046e861. Only the first twenty alternatives are considered.
    bool wildcard_match(const char *alternatives, const char *input)
    {
        if (!alternatives || !input)
        {
            return alternatives == nullptr && input == nullptr;
        }
        std::array<const char *, 20> starts{};
        std::size_t count = 1;
        starts[0] = alternatives;
        for (auto *cursor = alternatives; *cursor != '\0'; ++cursor)
        {
            if (*cursor == '|' && count < starts.size())
            {
                starts[count++] = cursor + 1;
            }
        }
        for (std::size_t index = 0; index < count; ++index)
        {
            if (match_wildcard_alternative(starts[index], input))
            {
                return true;
            }
        }
        return false;
    }

    // 0046e8d2. Eligible later exits replace the current choice with a 40-percent
    // genrdn(0,100) roll; this is intentionally not uniform reservoir sampling.
    int pick_valid_random_direction(std::uint32_t map, std::uint32_t room, RoomRecords &rooms, RandomSource &random)
    {
        const auto *record = rooms.get_room_data(room, map);
        if (!record)
        {
            return -1;
        }
        int selected = -1;
        for (int exit = 0; exit < 10; ++exit)
        {
            if (record->exitRooms[exit] == 0)
            {
                continue;
            }
            switch (record->exitTypes[exit])
            {
            case 0:
            case 2:
            case 5:
            case 7:
            case 11:
            case 19:
            case 24:
                if (selected == -1 || random.genrdn(0, 100) < 40)
                {
                    selected = exit;
                }
                break;
            default:
                break;
            }
        }
        return selected;
    }

    // 0042131f. Both energy fields are unsigned for comparisons but the addition
    // wraps at sixteen bits, as it does in the original word-sized operation.
    void energy_update_character(int user, PlayerRecords &players, const AutocombatState &combat,
                                 CharacterEnergyRuntime &runtime)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0040u);
        if (player->energyAtBA < player->energyAtB8 || (player->flagsAt6F4 & 0x0200u) == 0)
        {
            player->energyAtBA = static_cast<std::uint16_t>(player->energyAtBA + player->energyAtB8);
            if (player->energyAtBA > player->energyAtB8 && !is_inside_autocombat(user, combat))
            {
                player->energyAtBA = player->energyAtB8;
            }
        }
        if (player->encumbrancePercent > 66)
        {
            player->stateAt7C4 = 0;
        }
        runtime.validateAutoCombat(user);
    }

    // 0046e282. The native body does not check the get_player result before using
    // it as the player-table key and lock destination.
    void delete_player(int user, PlayerRecords &players, RecordDatabase &database)
    {
        auto *player = players.get_player(user);
        database.dfaSetBlk(RecordTable::player);
        if (database.dfaQuery(player, 30, 0, 0x37))
        {
            const auto position = database.dfaAbs();
            database.dfaGetAbsLock(player, position, 0, 0);
            database.dfaDelete();
        }
        database.dfaRstBlk();
    }

    namespace
    {
        void increment_spell_match_count(int &count)
        {
            static_assert(sizeof(int) == 4 && std::numeric_limits<int>::min() == -2147483647 - 1 &&
                          std::numeric_limits<int>::max() == 2147483647);
            const auto bits = static_cast<std::uint32_t>(count) + std::uint32_t{1};
            count = bits <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())
                        ? static_cast<int>(bits)
                        : static_cast<int>(static_cast<std::int64_t>(bits) - 0x100000000LL);
        }

        bool saveAbilityAllowed(std::int16_t ability, std::uint16_t profession, std::uint16_t level)
        {
            struct Requirement
            {
                    std::uint16_t profession;
                    std::uint16_t level;
            };

            static constexpr Requirement ability32[]{{1, 22}, {2, 20}, {3, 25}, {4, 27}, {11, 27}, {14, 22}};
            static constexpr Requirement ability186[]{{6, 25}, {7, 20}, {8, 20}, {9, 25}, {10, 25}, {14, 20}, {15, 27}};
            static constexpr Requirement ability187[]{{3, 27},  {4, 23},  {5, 20},  {6, 23},  {9, 27},
                                                      {10, 23}, {11, 23}, {12, 20}, {13, 20}, {14, 27}};

            const Requirement *begin = nullptr;
            const Requirement *end = nullptr;
            if (ability == 32)
            {
                begin = std::begin(ability32);
                end = std::end(ability32);
            }
            else if (ability == 186)
            {
                begin = std::begin(ability186);
                end = std::end(ability186);
            }
            else if (ability == 187)
            {
                begin = std::begin(ability187);
                end = std::end(ability187);
            }
            else
            {
                return true;
            }
            for (auto requirement = begin; requirement != end; ++requirement)
            {
                if (profession == requirement->profession && level >= requirement->level)
                {
                    return true;
                }
            }
            return false;
        }
    } // namespace

    // 0046df70. The three gated abilities are removed before either persistence or
    // the no-pass warning. Their paired ability values are deliberately retained.
    void save_player(int user, PlayerRecords &players, RecordDatabase &database, BufferedGameOutput &output)
    {
        auto *player = players.get_player(user);
        if (!player || player->bbsName[0] == '\0' || player->effectiveStrength == 5 ||
            (player->flagsAt700 & 0x2000u) == 0)
        {
            return;
        }

        for (std::size_t slot = 0; slot < std::size(player->abilityIds); ++slot)
        {
            if (!saveAbilityAllowed(player->abilityIds[slot], player->classId, player->level))
            {
                player->abilityIds[slot] = 0;
            }
        }

        if ((player->flagsAt700 & 0x8000u) == 0)
        {
            output.append("Your player has not been saved.  Please contact your sysop\r");
            output.append("to purchase an appropriate pass.\r");
            output.tell_user(user);
            return;
        }

        database.dfaSetBlk(RecordTable::player);
        if (database.dfaQuery(player, 30, 0, 0x37))
        {
            const auto position = database.dfaAbs();
            database.dfaGetAbsLock(nullptr, position, 0, 0);
            if (!database.dfaUpdateDup(player, sizeof *player))
            {
                database.internal_error("Failed save player", user);
            }
        }
        else if (!database.dfaInsertDup(player, sizeof *player))
        {
            database.internal_error("Duplicate user?", user);
        }
        database.dfaRstBlk();
    }

    // 0041ad5c. Prefix matches are counted across the full item table. The first
    // exact match wins, while ambiguous output begins only at the second match and
    // lists that second item before the saved first item, exactly as in the DLL.
    const ItemRecord *get_item_from_name(const char *query, const ShopRecord *shop, int *matchCount, ItemRecords &items,
                                         RecordDatabase &database, TextPrimitives &text, MultipleOptions &options,
                                         BufferedGameOutput &output)
    {
        if (!query || !matchCount)
        {
            return nullptr;
        }

        std::uint32_t firstNumber = 0;
        int matches = 0;
        const auto lastNumber = get_last_item_number(database);
        for (std::uint32_t number = 1; number <= lastNumber; ++number)
        {
            const auto *item = items.get_item_data(number);
            if (!item || ljnsame(query, item->name, text) == 0 || (shop && !shop_sells_item(shop, item)))
            {
                continue;
            }

            ++matches;
            if (firstNumber == 0)
            {
                firstNumber = number;
                if (text.sameas(item->name, query) != 0)
                {
                    return item;
                }
            }
            else if (matches == 2)
            {
                if (text.sameas(item->name, query) != 0)
                {
                    return item;
                }
                add_multiple_option(item->name, options, output);
                const auto *first = items.get_item_data(firstNumber);
                // The DLL passes +0xAD even when this second lookup returns null.
                const auto *firstName = first ? first->name : reinterpret_cast<const char *>(std::uintptr_t{0xad});
                add_multiple_option(firstName, options, output);
            }
            else
            {
                if (text.sameas(item->name, query) != 0)
                {
                    output.clrprf();
                    return item;
                }
                add_multiple_option(item->name, options, output);
            }
        }

        *matchCount = matches;
        if (matches == 1)
        {
            return items.get_item_data(firstNumber);
        }
        output.tell_user(output.currentUser());
        return nullptr;
    }

    // 0041aeb8. This catalog-only form counts each of the shop's twenty slots,
    // including duplicate item IDs, and otherwise shares the global resolver's
    // exact-match and ambiguity behavior.
    const ItemRecord *get_shop_item_from_name(const char *query, const ShopRecord *shop, int *matchCount,
                                              ItemRecords &items, TextPrimitives &text, MultipleOptions &options,
                                              BufferedGameOutput &output)
    {
        if (!query || !shop || !matchCount)
        {
            return nullptr;
        }

        std::uint32_t firstNumber = 0;
        int matches = 0;
        for (std::size_t slot = 0; slot < 20; ++slot)
        {
            const auto number = shop->itemIds[slot];
            if (number == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(number);
            if (!item || ljnsame(query, item->name, text) == 0)
            {
                continue;
            }

            ++matches;
            if (firstNumber == 0)
            {
                if (text.sameas(item->name, query) != 0)
                {
                    return item;
                }
                // The DLL rereads this slot after sameas. A host callback may have
                // replaced it while comparing the name.
                firstNumber = shop->itemIds[slot];
            }
            else if (matches == 2)
            {
                if (text.sameas(item->name, query) != 0)
                {
                    return item;
                }
                add_multiple_option(item->name, options, output);
                const auto *first = items.get_item_data(firstNumber);
                // Preserve the native invalid-pointer path on a vanished record.
                const auto *firstName = first ? first->name : reinterpret_cast<const char *>(std::uintptr_t{0xad});
                add_multiple_option(firstName, options, output);
            }
            else
            {
                if (text.sameas(item->name, query) != 0)
                {
                    output.clrprf();
                    return item;
                }
                add_multiple_option(item->name, options, output);
            }
        }

        *matchCount = matches;
        if (matches == 1)
        {
            return items.get_item_data(firstNumber);
        }
        output.tell_user(output.currentUser());
        return nullptr;
    }

    // 00403390. Despite its name this is a collision predicate used during name
    // validation: true means the proposed name is already reserved by a player,
    // direction command, or known monster.
    bool find_user_name(const char *proposedName, RecordDatabase &database, MonsterRecords &monsters,
                        UserNameConflictRuntime &runtime)
    {
        if (!proposedName)
        {
            return true;
        }

        PlayerRecord record{};
        database.dfaSetBlk(RecordTable::player);
        const auto proposedBytes = std::strlen(proposedName) + 1;
        bool found = database.dfaAcqLock(&record, sizeof record, proposedName, proposedBytes, 1, 9, 0);
        const int repeatOperation = found ? 8 : 10;
        if (!found)
        {
            found = database.dfaAcqLock(&record, sizeof record, proposedName, proposedBytes, 1, 10, 0);
        }
        for (int visits = 0; found && visits < 10000; ++visits)
        {
            if (runtime.sameas(proposedName, record.name) != 0)
            {
                database.dfaRstBlk();
                return true;
            }
            found = database.dfaAcqLock(&record, sizeof record, record.name, sizeof record.name, 1, repeatOperation, 0);
        }
        database.dfaRstBlk();

        std::int32_t command = 0;
        if (runtime.parseCommand(command, proposedName) != 0)
        {
            return true;
        }

        const auto lastMonster = get_last_known_monster_number(database);
        for (std::uint32_t number = 1; number <= lastMonster; ++number)
        {
            const auto *monster = monsters.get_known_monster_data(number);
            if (monster && runtime.sameas(monster->name, proposedName) != 0)
            {
                return true;
            }
        }
        return false;
    }

    // 0046abb4. query is temporarily truncated one trailing word at a time and is
    // restored before return. Broken spell IDs are cleared from the player record.
    const SpellRecord *find_spell_in_spellbook(int user, char *query, int *wordCount, bool allowFullName,
                                               int *matchCount, PlayerRecords &players, SpellRecords &spells,
                                               SpellbookSearchPrimitives &text, MultipleOptions &options,
                                               BufferedGameOutput &output)
    {
        auto *player = players.get_player(user);
        if (!player || !query || !wordCount || !matchCount)
        {
            return nullptr;
        }
        if (player->maximumKnownSpells > 100)
        {
            player->maximumKnownSpells = 100;
        }

        bool exact = false;
        bool matched = false;
        std::uint32_t matchedNumber = 0;
        int removedWords = 0;
        int passes = 0;
        int populatedSlots = 0;
        char *last = query;
        do
        {
            ++passes;
            for (std::size_t slot = 0; slot < player->maximumKnownSpells && !exact; ++slot)
            {
                const auto number = player->knownSpells[slot];
                if (number == 0)
                {
                    continue;
                }
                ++populatedSlots;
                const auto *spell = spells.get_spell_data(number);
                if (!spell)
                {
                    player->knownSpells[slot] = 0;
                    continue;
                }
                if (spell->shortName[0] == '\0')
                {
                    if (ljnsame(query, spell->name, text) != 0)
                    {
                        add_multiple_option(spell->name, options, output);
                        increment_spell_match_count(*matchCount);
                        matched = true;
                        matchedNumber = spell->number;
                        if (text.sameas(query, spell->name) != 0)
                        {
                            exact = true;
                        }
                    }
                }
                else if (text.sameas(query, spell->shortName) != 0)
                {
                    exact = true;
                    matched = true;
                    increment_spell_match_count(*matchCount);
                    matchedNumber = spell->number;
                }
                else if (allowFullName && ljnsame(query, spell->name, text) != 0)
                {
                    increment_spell_match_count(*matchCount);
                    add_multiple_option(spell->name, options, output);
                    matched = true;
                    matchedNumber = spell->number;
                    if (text.sameas(query, spell->name) != 0)
                    {
                        exact = true;
                    }
                }
            }
            if (!matched)
            {
                last = text.lastWord(query);
                if (last && last != query)
                {
                    last[-1] = '\0';
                    ++removedWords;
                }
            }
        } while (!matched && last != query && populatedSlots != 0 && passes < 50);

        if (matched)
        {
            *wordCount = 1;
            for (auto *cursor = query; *cursor != '\0'; ++cursor)
            {
                const auto next = static_cast<unsigned char>(cursor[1]);
                if (next != 0 && std::isspace(next))
                {
                    ++*wordCount;
                }
            }
        }
        auto *restore = query;
        while (removedWords-- != 0)
        {
            while (*restore != '\0')
            {
                ++restore;
            }
            *restore = ' ';
        }
        const auto *result = matchedNumber == 0 ? nullptr : spells.get_spell_data(matchedNumber);
        if (exact)
        {
            *matchCount = 0;
        }
        return result;
    }

    // 004698e8.
    bool cmd_purge(PlayerRecord *player, int, PlayerRecords &players, SpellRecords &spells,
                   SpellbookSearchPrimitives &text, MultipleOptions &options, PurgeCommandRuntime &runtime)
    {
        if (runtime.argumentCount() < 2 || !player)
        {
            return false;
        }
        runtime.rstrin();
        int words = 0;
        int matches = 0;
        // The DLL reloads usrnum after rstrin and again after formatting.
        auto *query = runtime.argument(1);
        const int searchUser = runtime.currentUser();
        const auto *spell =
            find_spell_in_spellbook(searchUser, query, &words, true, &matches, players, spells, text, options, runtime);
        if (spell && matches < 2)
        {
            runtime.append(std::string("Purging spell ") + spell->name + " from your spellbook.\r");
            runtime.tell_user(runtime.currentUser());
            purge_spell_from_spellbook(*player, spell->number);
        }
        return true;
    }

    // 0046ae00. Rewinding to the saved output position recreates the native
    // prfptr restore after each recipient's prompt has been sent.
    int tell_group(std::uint8_t group, int excludedUser, GameSessions &sessions, PlayerRecords &players,
                   ReusableBroadcastOutput &output)
    {
        int recipients = 0;
        const auto position = output.bufferPosition();
        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, sessions) || user == excludedUser)
            {
                continue;
            }
            if (get_group_id(user, players) != group)
            {
                continue;
            }
            output.prf_prompt(user);
            output.tell_user(user);
            output.rewindBuffer(position);
            ++recipients;
        }
        output.clrprf();
        return recipients;
    }

    // 0046ae71. Unlike tell_group, the gang broadcaster has no excluded-user
    // argument, so a matching sender receives the message too.
    int tell_gang(const char *gangName, GameSessions &sessions, PlayerRecords &players, TextPrimitives &text,
                  ReusableBroadcastOutput &output)
    {
        int recipients = 0;
        const auto position = output.bufferPosition();
        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, sessions))
            {
                continue;
            }
            const auto *player = players.get_player(user);
            if (!player || text.sameas(player->gangNameAt6C8, gangName) == 0)
            {
                continue;
            }
            output.prf_prompt(user);
            output.tell_user(user);
            output.rewindBuffer(position);
            ++recipients;
        }
        output.clrprf();
        return recipients;
    }

} // namespace wccmmud
