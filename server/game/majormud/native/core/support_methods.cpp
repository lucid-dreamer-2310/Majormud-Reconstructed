#include "support_methods.hpp"
#include "equipment_methods.hpp"

#include "player_methods.hpp"

#include <cstring>
#include <new>
#include <utility>

namespace wccmmud
{

    // 00420476: only AL conveys the boolean result. The target must have HP <= 0.
    bool user_being_dragged(int user, PlayerRecords &players, GameSessions &sessions)
    {
        const auto *target = players.get_player(user);
        if (!target || target->healthAtB0 > 0)
        {
            return false;
        }
        for (int candidate = 0; candidate < sessions.terminalCount(); ++candidate)
        {
            if (!is_active_game_user(candidate, sessions))
            {
                continue;
            }
            const auto *player = players.get_player(candidate);
            if (player && (player->flagsAt6F4 & 2) != 0 && player->draggedUser == user)
            {
                return true;
            }
        }
        return false;
    }

    // 004204de: clear every matching active dragger, with no room or self filter.
    void stop_dragging_user(int user, PlayerRecords &players, GameSessions &sessions)
    {
        const auto *target = players.get_player(user);
        if (!target || target->healthAtB0 > 0)
        {
            return;
        }
        for (int candidate = 0; candidate < sessions.terminalCount(); ++candidate)
        {
            if (!is_active_game_user(candidate, sessions))
            {
                continue;
            }
            auto *player = players.get_player(candidate);
            if (player && (player->flagsAt6F4 & 2) != 0 && player->draggedUser == user)
            {
                player->flagsAt6F4 &= 0xfffd;
                player->draggedUser = -1;
            }
        }
    }

    namespace
    {
        template <class Record>
        const char *readRecordName(std::uint32_t number, RecordTable table, const char *fallback,
                                   RecordDatabase &database)
        {
            // Separate persistent buffers at 00495ed0 (race) and 00495eee (class).
            // TODO: native strcpy can overrun on malformed unterminated record names;
            // retain the existing bounded malformed-record behavior outside that domain.
            static char result[sizeof(Record::name) + 1]{};
            Record record{};
            const auto key = static_cast<std::uint16_t>(number);
            database.dfaSetBlk(table);
            const bool found = database.dfaAcqLock(&record, sizeof record, &key, sizeof key, 0, 5, 0);
            if (found)
            {
                std::size_t length = 0;
                while (length < sizeof record.name && record.name[length] != '\0')
                {
                    ++length;
                }
                std::memcpy(result, record.name, length);
                result[length] = '\0';
            }
            else
            {
                std::strcpy(result, fallback);
            }
            database.dfaRstBlk();
            return result;
        }

        std::uint8_t timerByte(const EvilEntry &entry)
        {
            return static_cast<std::uint8_t>(static_cast<std::uint32_t>(entry.timerAt08));
        }

        bool timerExpired(const EvilEntry &entry)
        {
            const auto timer = timerByte(entry);
            return timer == 0 || timer >= 0x80; // signed BYTE <= 0 in the DLL
        }
    } // namespace

    // 00423eb8. Name starts two bytes into the 0x7e-byte race record.
    const char *get_race_name(std::uint32_t number, RecordDatabase &database)
    {
        return readRecordName<RaceRecord>(number, RecordTable::race, "Race E0!", database);
    }

    // 00423f18. Same operation on the separate 0x9c-byte class record and block.
    const char *get_class_name(std::uint32_t number, RecordDatabase &database)
    {
        return readRecordName<ClassRecord>(number, RecordTable::profession, "Class E0!", database);
    }

    // 004325e0: inclusive slot maximum; first match wins. Never loads from disk.
    std::uint32_t find_monster_in_memory(const char *query, LogicalRecordCache<MonsterRecord> &monsters,
                                         MonsterNameMatcher &text)
    {
        for (std::uint32_t slot = 0; slot <= monsters.maximumSlotIndex(); ++slot)
        {
            const auto *monster = monsters.memory(static_cast<std::uint16_t>(slot));
            if (monster && monster->number != 0 && monster->number != 0xffff && text.samein(query, monster->name) != 0)
            {
                return monster->number;
            }
        }
        return 0;
    }

    namespace
    {
        template <class Record, class Number>
        Number lastRecordNumber(RecordTable table, std::size_t numberOffset, RecordDatabase &database)
        {
            Record record{};
            database.dfaSetBlk(table);
            Number result = 0;
            if (database.dfaAcqLock(&record, sizeof record, nullptr, 0, 0, 13, 0))
            {
                const auto position = database.dfaAbs();
                database.dfaGetAbsLock(&record, position, 0, 0);
                std::memcpy(&result, reinterpret_cast<const unsigned char *>(&record) + numberOffset, sizeof result);
            }
            database.dfaRstBlk();
            return result;
        }
    } // namespace

    // 00430d3d: the DLL clamps only item IDs, after restoring the database block.
    std::uint32_t get_last_item_number(RecordDatabase &database)
    {
        const auto result = lastRecordNumber<ItemRecord, std::uint32_t>(RecordTable::item, 0, database);
        return result > 50000 ? 50000 : result;
    }

    std::uint32_t get_last_known_monster_number(RecordDatabase &database)
    {
        return lastRecordNumber<KnownMonsterRecord, std::uint32_t>(RecordTable::knownMonster, 0, database);
    }

    // 00430e08: rooms are keyed map then room; this method returns the +4 room ID.
    std::uint32_t get_last_room_number(RecordDatabase &database)
    {
        return lastRecordNumber<RoomRecord, std::uint32_t>(RecordTable::room, offsetof(RoomRecord, roomNumber),
                                                           database);
    }

    std::uint16_t get_last_spell_number(RecordDatabase &database)
    {
        return lastRecordNumber<SpellRecord, std::uint16_t>(RecordTable::spell, 0, database);
    }

    std::uint32_t get_last_active_monster_number(RecordDatabase &database)
    {
        return lastRecordNumber<MonsterRecord, std::uint32_t>(RecordTable::monster, 0, database);
    }

    // 0041b010: IDs begin at one and are scanned inclusively through the last ID.
    const SpellRecord *get_spell_from_name(const char *query, SpellRecords &spells, RecordDatabase &database,
                                           TextPrimitives &text)
    {
        if (!query)
        {
            return nullptr;
        }
        const auto last = get_last_spell_number(database);
        for (std::uint32_t id = 1; id <= last; ++id)
        {
            const auto *spell = spells.get_spell_data(id);
            if (spell && ljnsame(query, spell->name, text) != 0)
            {
                return spell;
            }
        }
        return nullptr;
    }

    // 0041d7f6: false selects the game's abbreviation matcher; true requires the
    // stricter sameas comparison. The first match wins.
    int match_string(const char *query, const char *const *choices, bool exact, TextPrimitives &text)
    {
        if (!query || !choices)
        {
            return -1;
        }
        for (int index = 0; index < 1000 && choices[index]; ++index)
        {
            const bool matches =
                exact ? text.sameas(query, choices[index]) != 0 : ljnsame(query, choices[index], text) != 0;
            if (matches)
            {
                return index;
            }
        }
        return -1;
    }

    // 0046cc0c / 0046cc26. Used by load_player before applying defaults 14 and 10.
    bool valid_class_number(std::int32_t number)
    {
        return number >= 1 && number <= 17;
    }

    bool valid_race_number(std::int32_t number)
    {
        return number >= 1 && number <= 15;
    }

    const char *get_player_name(int user, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        return player ? player->name : nullptr;
    }

    // 0046a11c: result zero is ambiguous for user zero; targetType disambiguates it.
    // A user-zero match does not stop the scan, exactly as in the original loop.
    std::uint32_t find_any_action_target(const char *query, std::int32_t *targetType, GameSessions &sessions,
                                         PlayerRecords &players, LogicalRecordCache<MonsterRecord> &monsters,
                                         MonsterNameMatcher &monsterText, TextPrimitives &text)
    {
        if (!targetType)
        {
            return 0;
        }
        *targetType = 0;
        if (!query)
        {
            return 0;
        }
        std::uint32_t result = 0;
        for (int user = 0; user < sessions.terminalCount() && result == 0; ++user)
        {
            if (!is_active_game_user(user, sessions))
            {
                continue;
            }
            const auto *name = get_player_name(user, players);
            // The native root calls h_ljnsame even when get_player_name returns null.
            if (h_ljnsame(query, name, text) != 0)
            {
                *targetType = 1;
                result = static_cast<std::uint32_t>(user);
            }
        }
        if (*targetType == 0)
        {
            result = find_monster_in_memory(query, monsters, monsterText);
            if (result != 0)
            {
                *targetType = 2;
            }
        }
        return result;
    }

    // 00476ef4: keep empty pool nodes in place for later return operations.
    SpellRecord *acquire_spell_copy_buffer(SpellCopyPool &pool)
    {
        for (auto *node = pool.head.get(); node; node = node->next.get())
        {
            if (node->record)
            {
                return node->record.release();
            }
        }
        return new (std::nothrow) SpellRecord{};
    }

    // 00476f7d: no buffer allocation on lookup failure; copy all 0x104 bytes.
    SpellRecord *alloc_get_spell_data(std::uint32_t number, SpellRecords &spells, SpellCopyPool &pool)
    {
        const auto *source = spells.get_spell_data(number);
        if (!source)
        {
            return nullptr;
        }
        auto *copy = acquire_spell_copy_buffer(pool);
        if (!copy)
        {
            return nullptr;
        }
        std::memcpy(copy, source, sizeof *copy);
        return copy;
    }

    // 00476f22: reuse the first empty slot, otherwise prepend a new pool node.
    // Failure to allocate that node frees the supplied buffer instead of caching it.
    void free_spell_data(SpellRecord *&record, SpellCopyPool &pool)
    {
        for (auto *node = pool.head.get(); node; node = node->next.get())
        {
            if (!node->record)
            {
                node->record.reset(record);
                record = nullptr;
                return;
            }
        }
        auto node = std::unique_ptr<SpellCopyNode>(new (std::nothrow) SpellCopyNode{});
        if (node)
        {
            node->next = std::move(pool.head);
            node->record.reset(record);
            pool.head = std::move(node);
        }
        else
        {
            delete record;
        }
        record = nullptr;
    }

    EvilEntry *allocate_evil_entry(EvilEntryMemory &memory)
    {
        return memory.allocateZeroed();
    }

    namespace
    {
        constexpr auto evilWarningPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                           "\x1b[[\x1b[1;33m| \b \b \b \b]";
        constexpr auto darkCloudPrefix = "\x1b[[\x1b[1;30m| \b \b \b \b]";

        std::uint8_t rejectEvilAction(int user, std::string_view message, EvilPointRuntime &runtime)
        {
            runtime.append(evilWarningPrefix);
            runtime.append(message);
            runtime.tell_user(user);
            return 1;
        }

        std::int32_t multiplyEvilPoints(std::int32_t value, std::int32_t factor)
        {
            const auto product =
                static_cast<std::int32_t>(static_cast<std::uint32_t>(value) * static_cast<std::uint32_t>(factor));
            if (product > 32000 || product < -32000)
            {
                return static_cast<std::int32_t>(static_cast<std::uint32_t>(value) * 32000U);
            }
            return product;
        }

        void addLegalScore(PlayerRecord &player, std::int32_t &points)
        {
            const auto oldScore = static_cast<std::int32_t>(player.legalScore);
            // Native ADD wraps a DWORD before each signed comparison. Signed C++
            // addition can instead make the second comparison a points-sign test.
            const auto wrappedSum = [&]
            {
                const auto bits = static_cast<std::uint32_t>(oldScore) + static_cast<std::uint32_t>(points);
                std::int32_t sum;
                std::memcpy(&sum, &bits, sizeof sum);
                return sum;
            };
            if (oldScore < 0 && wrappedSum() < 10)
            {
                points = 10 - oldScore;
            }
            if (oldScore < 30000 && wrappedSum() > oldScore)
            {
                player.legalScore = static_cast<std::int16_t>(static_cast<std::uint16_t>(player.legalScore) +
                                                              static_cast<std::uint16_t>(points));
            }
            player.flagsAt700 |= 0x0040U;
        }
    } // namespace

    // 0044e49c. This routine awards the game's positive "evil" score, optionally
    // replacing a directed relationship timer and refreshing legal-level gear.
    std::uint8_t add_evil_points(int user, int otherUser, std::int32_t points, std::uint8_t timer, std::uint8_t mode,
                                 EvilPointState &state, EvilPointRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        if (!player || state.gameMode == 2)
        {
            return 0;
        }
        const auto oldLegalLevel = get_legal_level(player->legalScore);
        bool removeExisting = false;

        if (otherUser >= 0)
        {
            auto *other = runtime.get_player(otherUser);
            if (!other)
            {
                return 0;
            }
            if (mode == 0)
            {
                const auto relationship = should_give_evil(user, otherUser, state.entries);
                if (relationship == 0)
                {
                    return 0;
                }
                removeExisting = relationship == 1;
            }
            else
            {
                if (already_evil(user, otherUser, state.entries) == 2)
                {
                    mode = 1;
                }
                removeExisting = true;
            }

            if (other->legalScore < 30)
            {
                if ((player->flagsAt700 & 0x0010U) != 0)
                {
                    return rejectEvilAction(user, "To do this action, you must turn off your evil warnings.\r",
                                            runtime);
                }
                if (player->legalScore > 300)
                {
                    return rejectEvilAction(user, "You have progressed too far to the evil side to do this action.\r",
                                            runtime);
                }
                if (static_cast<std::uint8_t>(player->robberyRestrictionAt544) == 0xf6 &&
                    state.restrictedLifestyleRules)
                {
                    return rejectEvilAction(user, "You have chosen a way of life which does not allow this action.\r",
                                            runtime);
                }

                runtime.append(darkCloudPrefix);
                runtime.append("A dark cloud passes over you\r");
                runtime.tell_user(user);

                if (static_cast<std::uint8_t>(other->robberyRestrictionAt544) == 0xf6 && state.restrictedLifestyleRules)
                {
                    points = points == 0 ? 10 : multiplyEvilPoints(points, 3);
                }
                else if (other->legalScore < -200)
                {
                    points = multiplyEvilPoints(points, 3);
                }
                else if (other->legalScore < -50)
                {
                    points = multiplyEvilPoints(points, 2);
                }
                addLegalScore(*player, points);
            }
            else
            {
                points = 0;
            }

            if (removeExisting)
            {
                remove_single_timer(user, otherUser, state.terminalCount, state.entries, runtime);
            }
            add_evil_timer(user, otherUser, timer, points, mode, state.entries, runtime);
        }
        else
        {
            if ((player->flagsAt700 & 0x0010U) != 0)
            {
                return rejectEvilAction(user, "To do this action, you must turn off your evil warnings.\r", runtime);
            }
            if (player->legalScore > 300)
            {
                return rejectEvilAction(user, "You have progressed too far to the evil side to do this action.\r",
                                        runtime);
            }
            if (static_cast<std::uint8_t>(player->robberyRestrictionAt544) == 0xf6 && state.restrictedLifestyleRules)
            {
                return rejectEvilAction(user, "You have chosen a way of life which does not allow this action.\r",
                                        runtime);
            }

            runtime.append(darkCloudPrefix);
            runtime.append("A dark cloud passes over you\r");
            runtime.tell_user(user);
            addLegalScore(*player, points);
        }

        if (get_legal_level(player->legalScore) != oldLegalLevel)
        {
            runtime.updateAllowedWornItems(*player, user);
        }
        return 0;
    }

    // 0044e918: duplicates are rejected by already_evil's first-match status.
    // New nodes append at the tail, unlike the forget-list's prepend behavior.
    void add_evil_timer(int user, int otherUser, std::uint8_t timer, std::int32_t retaliation, std::uint8_t mode,
                        EvilEntry *&head, EvilEntryMemory &memory)
    {
        if (already_evil(user, otherUser, head) != 0)
        {
            return;
        }
        auto *entry = allocate_evil_entry(memory);
        if (!entry)
        {
            return;
        }
        entry->user = user;
        entry->otherUser = otherUser;
        entry->timerAt08 = timer;
        entry->retaliationAt0C = retaliation;
        entry->flags = mode == 0 ? 0 : mode == 2 ? 3 : 1;
        entry->next = nullptr;
        if (!head)
        {
            head = entry;
            return;
        }
        auto *tail = head;
        while (tail->next)
        {
            tail = tail->next;
        }
        tail->next = entry;
    }

    // 0044e3dd. A matching head is removed once and returns immediately. When the
    // head does not match, traversal keeps its predecessor in place after unlinking
    // so every matching later node is removed, including adjacent duplicates.
    void remove_single_timer(int user, int otherUser, int terminalCount, EvilEntry *&head, EvilEntryReleaser &memory)
    {
        if (user < 0 || user > terminalCount || !head)
        {
            return;
        }
        if (head->user == user && head->otherUser == otherUser)
        {
            auto *removed = head;
            head = head->next;
            memory.release(removed);
            return;
        }

        auto *current = head;
        while (current->next)
        {
            if (current->next->user == user && current->next->otherUser == otherUser)
            {
                auto *removed = current->next;
                current->next = removed->next;
                memory.release(removed);
            }
            else
            {
                current = current->next;
            }
        }
    }

    // 0044ea29: a nonmatching node is never advanced, so it consumes the remaining
    // 1000-iteration guard and prevents later entries from being displayed.
    void display_evil_timers(const PlayerRecord *viewer, int user, const EvilEntry *head, PlayerRecords &players,
                             EvilTimerOutput &output)
    {
        if (!viewer)
        {
            return;
        }
        auto *entry = head;
        for (int visited = 0; entry && visited < 1000; ++visited)
        {
            if (entry->user != user)
            {
                continue;
            }
            const auto *other = players.get_player(entry->otherUser);
            if (other)
            {
                const auto action = (entry->flags & 1) != 0 ? " robbed " : " attacked ";
                const auto timer = static_cast<int>(static_cast<std::int8_t>(timerByte(*entry)));
                output.append(std::string(viewer->name) + action + other->name + " " + std::to_string(timer) +
                              " rounds to go.\r");
            }
            entry = entry->next;
        }
    }

    // 0044e98e: the multi-node path examines successors only. Do not "fix" the head.
    void cleanup_evil_timers(EvilEntry *&head, EvilEntryReleaser &memory)
    {
        if (!head)
        {
            return;
        }
        if (!head->next)
        {
            if (timerExpired(*head))
            {
                auto *expired = head;
                head = nullptr;
                memory.release(expired);
            }
            return;
        }
        auto *current = head;
        while (current->next)
        {
            auto *candidate = current->next;
            if (timerExpired(*candidate))
            {
                current->next = candidate->next;
                memory.release(candidate);
            }
            else
            {
                current = candidate;
            }
        }
    }

    // 0044e9f3: visit at most 1000 nodes, decrement matching BYTEs with wrap,
    // then clean up the entire list, including entries for other users.
    void decrement_evil_timers(int user, EvilEntry *&head, EvilEntryReleaser &memory)
    {
        if (!head)
        {
            return;
        }
        auto *current = head;
        for (int visited = 0; current && visited < 1000; ++visited)
        {
            if (current->user == user)
            {
                const auto nextTimer = static_cast<std::uint8_t>(timerByte(*current) - 1);
                const auto bits = (static_cast<std::uint32_t>(current->timerAt08) & 0xffffff00u) | nextTimer;
                // Preserve the upper bytes without an out-of-range signed cast.
                std::memcpy(&current->timerAt08, &bits, sizeof bits);
            }
            current = current->next;
        }
        cleanup_evil_timers(head, memory);
    }

    namespace
    {

        void append_forgive_debug(std::string_view prefix, std::string_view secondLabel, int first,
                                  const char *firstName, int second, const char *secondName, ForgiveRuntime &runtime)
        {
            runtime.append(prefix);
            runtime.append("(");
            runtime.append(std::to_string(first));
            runtime.append(") ");
            runtime.append(firstName);
            runtime.append(secondLabel);
            runtime.append("(");
            runtime.append(std::to_string(second));
            runtime.append(") ");
            runtime.append(secondName);
            runtime.append("\r");
        }

        std::int16_t subtract_wrapped(std::int16_t value, std::int32_t amount)
        {
            return static_cast<std::int16_t>(static_cast<std::uint16_t>(value) - static_cast<std::uint16_t>(amount));
        }

    } // namespace

    // 0044ef1e. The non-head removal path contains a native unlink/free defect: it
    // links around the matching node, then releases the PREVIOUS node. This draft
    // retains that exact behavior so the corruption risk remains visible.
    bool attempt_to_forgive(int targetUser, int forgivingUser, EvilEntry *&head, ForgiveRuntime &runtime)
    {
        auto *player = runtime.get_player(targetUser);
        if (!player || !head)
        {
            return false;
        }

        auto *originalHead = head;
        auto *previous = originalHead;
        auto *current = originalHead->next;
        if (runtime.privilegedCurrentUser())
        {
            const auto *secondName = get_player_name(targetUser, runtime);
            const auto *firstName = get_player_name(forgivingUser, runtime);
            append_forgive_debug("Forgiving: ", " To Forgive: ", forgivingUser, firstName, targetUser, secondName,
                                 runtime);
        }

        const auto matches = [&](const EvilEntry &entry)
        { return entry.otherUser == forgivingUser && entry.user == targetUser; };
        const auto forgive = [&](EvilEntry &entry)
        {
            player->legalScore = subtract_wrapped(player->legalScore, entry.retaliationAt0C);
            entry.retaliationAt0C = 0;
            runtime.updateAllowedWornItems(*player, targetUser);
        };

        if (matches(*originalHead))
        {
            forgive(*originalHead);
            // The original reloads the global head for its next link after the
            // equipment callback, but releases the head saved before diagnostics.
            head = head->next;
            runtime.release(originalHead);
            return true;
        }

        while (current)
        {
            if (runtime.privilegedCurrentUser())
            {
                const auto *secondName = get_player_name(current->otherUser, runtime);
                const auto second = current->otherUser;
                const auto *firstName = get_player_name(current->user, runtime);
                const auto first = current->user;
                append_forgive_debug("List: Attacker ", " Target ", first, firstName, second, secondName, runtime);
            }
            if (matches(*current))
            {
                forgive(*current);
                previous->next = current->next;
                runtime.release(previous); // assembly 0044f04f, not current
                return true;
            }
            previous = current;
            current = current->next;
        }
        return false;
    }

    // 0045846a. Only action-target type 1 is a player eligible for forgiveness.
    bool cmd_forgive(PlayerRecord *player, EvilEntry *&head, MultipleOptions &options, ForgiveRuntime &runtime)
    {
        if (!player || runtime.argumentCount() < 2)
        {
            return false;
        }
        runtime.rstrin();
        std::int32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        std::int32_t ordinal = 0;
        const auto target = runtime.findActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1),
                                                     targetType, auxiliary, ordinal, 0x82);
        if ((targetType & 0x20) != 0)
        {
            terminate_multiple_matches(0, options, runtime);
            return true;
        }
        terminate_multiple_matches(1, options, runtime);
        if (targetType == 0)
        {
            runtime.append("\x1b[[\x1b[1;31;40m| \b \b \b \b \b]");
            runtime.append("You do not see ");
            runtime.append(runtime.argument(1));
            runtime.append(" here!\r");
            runtime.tell_user(runtime.currentUser());
            return true;
        }
        if (targetType != 1)
        {
            return false;
        }

        if (attempt_to_forgive(static_cast<int>(target), runtime.currentUser(), head, runtime))
        {
            runtime.append("The gods have forgiven you for your action.\r");
            runtime.prfPrompt(static_cast<int>(target));
            runtime.tell_user(static_cast<int>(target));
            // The original evaluates the second printf argument first, before
            // appending any actor-message bytes to the shared output buffer.
            const auto *possessive = possessive_pronoun(static_cast<int>(target), runtime);
            const auto *object = object_pronoun(static_cast<int>(target), runtime);
            runtime.append("The gods have forgiven ");
            runtime.append(object);
            runtime.append(" for ");
            runtime.append(possessive);
            runtime.append(" action.\r");
        }
        else
        {
            const auto *possessive = possessive_pronoun(static_cast<int>(target), runtime);
            const auto *object = object_pronoun(static_cast<int>(target), runtime);
            runtime.append("The gods refuse to forgive ");
            runtime.append(object);
            runtime.append(" for ");
            runtime.append(possessive);
            runtime.append(" actions.\r");
        }
        runtime.tell_user(runtime.currentUser());
        return true;
    }

} // namespace wccmmud
