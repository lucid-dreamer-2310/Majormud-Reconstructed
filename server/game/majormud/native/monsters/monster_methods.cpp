#include "monster_methods.hpp"

#include <array>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>

namespace wccmmud
{
    namespace
    {
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto cyanHeading = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                     "\x1b[[\x1b[1;36m| \b \b \b \b]";
        constexpr auto whiteText = "\x1b[[\x1b[0;37m| \b \b \b \b]";

        void appendMonsterReply(MonsterQuestionRuntime &runtime, const char *name, std::string_view suffix)
        {
            runtime.append(clearLine);
            runtime.append(name);
            runtime.append(suffix);
            runtime.tell_user(runtime.currentUser());
        }

        void appendNumber(MonsterDescriptionRuntime &runtime, std::string_view prefix, std::int64_t value,
                          std::string_view suffix = {})
        {
            runtime.append(prefix);
            runtime.append(std::to_string(value));
            runtime.append(suffix);
        }

        const char *monsterPronoun(std::uint8_t gender)
        {
            static constexpr std::array<const char *, 3> pronouns{"It", "He", "She"};
            return gender < pronouns.size() ? pronouns[gender] : pronouns[0];
        }

        // CW3220MT.DLL _atol accumulates the low DWORD without saturation. The
        // original question handler passes those bits to display_LONG_text.
        std::uint32_t questionAtolBits(const char *value)
        {
            auto *cursor = reinterpret_cast<const unsigned char *>(value);
            auto isSpace = [](unsigned char ch)
            { return (ch >= 9 && ch <= 13) || ch == ' ' || (ch >= 0x80 && (ch & 1u) == 0); };
            while (isSpace(*cursor))
            {
                ++cursor;
            }
            const bool negative = *cursor == '-';
            if (*cursor == '+' || *cursor == '-')
            {
                ++cursor;
            }
            std::uint32_t bits = 0;
            while (*cursor >= '0' && *cursor <= '9')
            {
                bits = bits * 10u + static_cast<std::uint32_t>(*cursor - '0');
                ++cursor;
            }
            return negative ? 0u - bits : bits;
        }
    } // namespace

    // 0043254c.
    int delete_monster(std::uint32_t number, LogicalRecordCache<MonsterRecord> &monsters, RecordDatabase &database,
                       MonsterDeletionLog &log)
    {
        auto *monster = monsters.get(number);
        if (!monster)
        {
            database.shocst("Couldn't find delete monster", "Monster Number: " + std::to_string(number));
            log.log("Couldn't find delete monster " + std::to_string(number) + "\n");
            return 1;
        }

        database.dfaSetBlk(RecordTable::monster);
        if (database.dfaAcqLock(monster, sizeof *monster, &number, sizeof number, 0, 5, 0))
        {
            --monsters.statistics.occupied;
            database.dfaDelete();
        }
        database.dfaRstBlk();
        std::memset(monster, 0, sizeof *monster);
        monster->number = 0xffff;
        return 0;
    }

    // 00429812. Ability 0x47 is the confusion chance; ability 0x65 optionally
    // selects a message whose second line is formatted with the monster name.
    bool check_monster_confusion(MonsterRecord *monster, MonsterRecords &monsterRecords, SpellRecords &spells,
                                 ItemRecords &items, MessageCache &messages, ActionMessageOutput &output,
                                 RandomSource &random)
    {
        if (!monster)
        {
            return false;
        }
        const auto chance = get_monster_ability_value(0x47, 0, monster, nullptr, monsterRecords, spells, items);
        if (chance <= 0 || random.genrdn(0, 100) >= chance)
        {
            return false;
        }

        const auto messageNumber = static_cast<std::uint32_t>(
            get_monster_ability_value(0x65, 0, monster, nullptr, monsterRecords, spells, items));
        const auto *message = messageNumber == 0 ? nullptr : messages.get_message_data(messageNumber);
        if (message)
        {
            output.appendNameFormat(message_line(*message, 2), monster->name);
            output.append("\r");
        }
        else
        {
            output.append(monster->name);
            output.append(" looks around stupidly and foams at the mouth!\r");
        }
        output.tell_room(monster->mapNumber, monster->roomNumber, -1, -1, 0, 1, 1, 0xff);
        return true;
    }

    // 00429692. One random roll is shared by every room candidate. The scan stops
    // after one attack or when the player's +0x6f0 counter was already positive.
    bool give_monsters_a_free_attack(int user, PlayerRecords &players, RoomRecords &rooms, MonsterRecords &monsters,
                                     TextPrimitives &text, MonsterFreeAttackRuntime &runtime)
    {
        auto *player = players.get_player(user);
        const auto roll = runtime.genrdn(0, 100);
        if (!player)
        {
            return false;
        }

        const auto startingLives = player->livesRemaining;
        auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        if (room)
        {
            for (int slot = 0; slot < 15 && player->sneakBlockAt6F0 < 1; ++slot)
            {
                if (room->monsterIds[slot] == 0)
                {
                    continue;
                }
                const auto *monster = monsters.get_monster_data(room->monsterIds[slot]);
                if (!monster || roll > monster->followChanceAt108)
                {
                    continue;
                }

                const bool sameOwner = text.sameas(monster->ownerName, player->name) != 0;
                const bool ownerOnlyState = monster->stateAt106 == 4 || monster->stateAt106 == 0 ||
                                            monster->stateAt106 == 3 || monster->kindAt12C == 0x25;

                bool attacks = false;
                if (ownerOnlyState)
                {
                    attacks = sameOwner && monster->attackBlockAt116 == 0;
                }
                else if (monster->stateAt106 != 6 || player->legalScore < 0x50)
                {
                    // For ordinary non-owned monsters the native path does not
                    // consult attackBlockAt116. It checks the byte only when the
                    // owner name matches.
                    attacks = !sameOwner || monster->attackBlockAt116 == 0;
                }
                if (!attacks)
                {
                    continue;
                }

                ++player->sneakBlockAt6F0;
                runtime.attackMonsterUser(monster->number, user);
                break;
            }
        }
        return player->livesRemaining != startingLives;
    }

    // 00420834. Part zero is a newline-delimited PATTERN:text-number table. Both
    // the supplied question and each pattern are uppercased before strstr matching.
    void ask_monster_a_question(std::uint32_t monsterNumber, char *question, MonsterRecords &monsters,
                                TextBlockTable &blocks, ActionExecutor &actions, TextPrimitives &text,
                                MonsterQuestionRuntime &runtime)
    {
        // 00420834 borrows before any record lookup and returns even a null
        // allocation through 00433752. Children run while this record is held.
        struct ReturnBuffer
        {
                TextBlockRecord *record;
                TextBlockBufferPool &pool;

                ~ReturnBuffer()
                {
                    release_text_block_buffer(record, pool);
                }
        } scratch{acquire_text_block_buffer(blocks.textBlockBuffers()), blocks.textBlockBuffers()};

        const auto *monster = monsters.get_monster_data(monsterNumber);
        if (!monster)
        {
            return;
        }

        if (question)
        {
            for (auto *cursor = question; *cursor != '\0'; ++cursor)
            {
                *cursor = static_cast<char>(std::toupper(static_cast<unsigned char>(*cursor)));
            }
        }

        const auto *known = monsters.get_known_monster_data(monster->templateId);
        if (!known)
        {
            return;
        }
        if (known->questionTextAt11C == 0 || !scratch.record)
        {
            appendMonsterReply(runtime, monster->name, " has nothing to tell you!\r");
            return;
        }

        auto *block = scratch.record;
        if (!get_text_block_into(blocks, known->questionTextAt11C, 0, block) ||
            block->number != known->questionTextAt11C)
        {
            // 00420834 post-get_text_block branch: failure or mismatch only frees
            // the scratch block; the original sends no player-facing response.
            return;
        }

        if (!question)
        {
            if (block->linkTo == 0)
            {
                appendMonsterReply(runtime, monster->name, " doesn't understand you.\r");
            }
            else
            {
                (void)display_LONG_text(block->linkTo, monster->name, blocks, runtime);
            }
            return;
        }

        auto *pattern = block->encodedText;
        for (;;)
        {
            auto *colon = std::strchr(pattern, ':');
            if (!colon || *colon == '\0')
            {
                break;
            }
            *colon = '\0';
            auto *response = colon + 1;
            for (auto *cursor = pattern; *cursor; ++cursor)
            {
                *cursor = static_cast<char>(std::toupper(static_cast<unsigned char>(*cursor)));
            }
            const char *match = std::strstr(question, pattern);

            if (runtime.diagnosticsEnabled(runtime.currentUser()))
            {
                runtime.append(clearLine);
                runtime.append("->");
                runtime.append(text.skpwht(question));
                runtime.append("<-->");
                runtime.append(match ? text.skpwht(match) : pattern);
                runtime.append("<-\r");
                runtime.tell_user(runtime.currentUser());
            }

            if (match)
            {
                const auto responseBlock = questionAtolBits(response);
                const auto link = display_LONG_text(responseBlock, monster->name, blocks, runtime);
                if (link != 0)
                {
                    (void)perform_text_block_as_special_command(runtime.currentUser(), link, blocks, actions);
                }
                return;
            }

            pattern = response;
            while (*pattern && *pattern != '\n')
            {
                ++pattern;
            }
            if (*pattern)
            {
                ++pattern;
            }
        }

        appendMonsterReply(runtime, monster->name, " has nothing to tell you!\r");
    }

    bool MonsterDescriptionRuntime::monsterHasAbility(std::uint32_t ability, std::uint32_t number,
                                                      const MonsterRecord &monster, const KnownMonsterRecord *known,
                                                      MonsterRecords &monsters, SpellRecords &spells,
                                                      ItemRecords &items)
    {
        return monster_has_ability(ability, number, monster, known, monsters, spells, items);
    }

    std::int32_t MonsterDescriptionRuntime::monsterAbilityValue(std::uint32_t ability, std::uint32_t number,
                                                                const MonsterRecord *monster,
                                                                const KnownMonsterRecord *known,
                                                                MonsterRecords &monsters, SpellRecords &spells,
                                                                ItemRecords &items)
    {
        return get_monster_ability_value(ability, number, monster, known, monsters, spells, items);
    }

    std::int32_t MonsterDescriptionRuntime::spellAbilityValue(std::uint32_t ability, std::uint32_t number,
                                                              const SpellRecord *spell, SpellRecords &spells)
    {
        return get_spell_ability_value(ability, number, spell, spells);
    }

    const MessageRecord *MonsterDescriptionRuntime::messageData(std::uint32_t number, MessageCache &messages)
    {
        return messages.get_message_data(number);
    }

    std::string_view MonsterDescriptionRuntime::sprUnsignedLong(std::uint32_t value)
    {
        sprScratch_ = std::to_string(value);
        return sprScratch_;
    }

    // 004390f7. This combines the monster heading, optional diagnostics, the four
    // contiguous description fields, health state, poison state, and spell status
    // messages. The native ability-178 lookup passes monster number 0xffffffff;
    // its getter therefore normally rejects the supplied record and returns zero.
    void display_monster_desc(std::uint32_t monsterNumber, MonsterRecords &monsters, SpellRecords &spells,
                              ItemRecords &items, MessageCache &messages, MonsterDescriptionRuntime &runtime)
    {
        const auto *monster = monsters.get_monster_data(monsterNumber);
        if (!monster)
        {
            runtime.internalError("no monster", runtime.currentUser());
            return;
        }
        auto *known = const_cast<KnownMonsterRecord *>(monsters.get_known_monster_data(monster->templateId));
        if (!known)
        {
            runtime.internalError("no monster", runtime.currentUser());
            return;
        }

        runtime.append(cyanHeading);
        runtime.append(std::string(monster->name) + whiteText + "\r");

        if (runtime.diagnosticsEnabled(runtime.currentUser()))
        {
            runtime.append("Level: " + std::to_string(static_cast<std::int32_t>(monster->levelAt08)) +
                           ", Hit Points: " + std::to_string(monster->currentHealthAt18) + ". Active# " +
                           std::to_string(static_cast<std::int32_t>(monster->number)) + " Known# " +
                           std::to_string(static_cast<std::int32_t>(monster->templateId)) + "\r");

            runtime.append("Following: '" + std::string(monster->ownerName) + "' (" +
                           (monster->attackBlockAt116 == 0 ? "Foe" : "Friend") +
                           "), Inactive for: " + std::to_string(monster->lostOwnerTicksAt124) + " rounds\r");
            runtime.append("Generated room: " + std::string(runtime.sprUnsignedLong(monster->generatedRoomAt120)) +
                           "\r");

            for (std::size_t slot = 0; slot < std::size(monster->activeSpells); ++slot)
            {
                if (monster->activeSpells[slot] == 0)
                {
                    continue;
                }
                const auto *spell = spells.get_spell_data(monster->activeSpells[slot]);
                if (!spell)
                {
                    continue;
                }
                runtime.append("Spell: " + std::string(spell->name) + "  (" +
                               std::to_string(monster->activeSpellValues[slot]) + ")\r");
                for (std::size_t ability = 0; ability < std::size(spell->abilityIds); ++ability)
                {
                    if (spell->abilityIds[ability] == 0)
                    {
                        continue;
                    }
                    runtime.append("Ability: " + std::to_string(spell->abilityIds[ability]) + " (" +
                                   std::to_string(spell->abilityValues[ability]) + ")\r");
                }
            }
            for (std::size_t slot = 0; slot < std::size(known->abilityIds); ++slot)
            {
                if (known->abilityIds[slot] == 0)
                {
                    continue;
                }
                runtime.append("Ability: " + std::string(runtime.abilityName(known->abilityIds[slot])) + " (" +
                               std::to_string(known->abilityValues[slot]) + ")\r");
            }
            for (const auto item : monster->equipmentAtB4)
            {
                if (item == 0)
                {
                    continue;
                }
                runtime.append("Item: " + std::to_string(static_cast<std::int32_t>(item)) + "\r");
            }
        }

        if (runtime.monsterHasAbility(9, 0, *monster, known, monsters, spells, items))
        {
            runtime.append("A shadowy figure\r");
            runtime.tell_user(runtime.currentUser());
            return;
        }

        const auto longDescription =
            runtime.monsterAbilityValue(0xb2, 0xffffffffu, monster, known, monsters, spells, items);
        if (longDescription != 0)
        {
            runtime.displayLongText(static_cast<std::uint32_t>(longDescription), nullptr);
            return;
        }

        const int user = runtime.currentUser();
        runtime.setTerminalTextSwitch(user, 0x4f);
        if (known->descriptionsAt1D4[0][0] != '\0')
        {
            for (auto &field : known->descriptionsAt1D4)
            {
                if (field[0] == '\0')
                {
                    break;
                }
                runtime.depad(field);
                runtime.append(std::string(field) + " ");
            }
            runtime.append("\r");
        }

        // The native record requires a positive maximum and traps on zero.
        const auto healthPercent =
            static_cast<std::int32_t>(monster->currentHealthAt18) * 100 / known->maximumHitPointsAt78;
        const char *wound = nullptr;
        if (healthPercent < 20)
        {
            wound = "very critically wounded";
        }
        else if (healthPercent < 30)
        {
            wound = "critically wounded";
        }
        else if (healthPercent < 50)
        {
            wound = "severely wounded";
        }
        else if (healthPercent < 70)
        {
            wound = "heavily wounded";
        }
        else if (healthPercent < 85)
        {
            wound = "moderately wounded";
        }
        else if (healthPercent < 100)
        {
            wound = "slightly wounded";
        }
        else
        {
            wound = "unwounded";
        }

        const auto *pronoun = monsterPronoun(known->genderAt2F0);
        runtime.append(std::string(pronoun) + " appears to be " + wound + ".\r");
        if (monster->slowDrainAt14 > 0)
        {
            runtime.append(std::string(pronoun) + " is poisoned!\r");
        }

        for (const auto spellId : monster->activeSpells)
        {
            if (spellId == 0)
            {
                continue;
            }
            const auto *spell = spells.get_spell_data(spellId);
            if (!spell)
            {
                continue;
            }
            const auto messageNumber = runtime.spellAbilityValue(0x73, 0, spell, spells);
            if (messageNumber == 0)
            {
                continue;
            }
            const auto *message = runtime.messageData(static_cast<std::uint32_t>(messageNumber), messages);
            if (!message || message->line2[0] == '\0')
            {
                continue;
            }
            runtime.appendNameFormat(message_line(*message, 2), pronoun);
            runtime.append("\r");
        }
        runtime.tell_user(runtime.currentUser());
        runtime.setTerminalTextSwitch(runtime.currentUser(), 0);
    }

    // 004203db. The native loop excludes the cache's configured maximum slot.
    void dismiss_users_angels(int user, PlayerRecords &players, LogicalRecordCache<MonsterRecord> &monsters,
                              TextPrimitives &text, MonsterLifecycleRuntime &runtime)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }
        const auto legal = static_cast<std::uint8_t>(get_legal_level(player->legalScore));
        if (legal != 4 && legal != 5)
        {
            return;
        }

        for (std::uint32_t slot = 0; slot < monsters.maximumSlotIndex(); ++slot)
        {
            auto *monster = monsters.memory(static_cast<std::uint16_t>(slot));
            if (!monster || monster->number == 0 || monster->number == 0xffff || monster->attackBlockAt116 != 0 ||
                monster->kindAt12C != 0x25 || text.sameas(monster->ownerName, player->name) == 0)
            {
                continue;
            }
            runtime.retireMonster(*monster, true);
        }
    }

    // 00421c06. The otherwise unused operation-13 read is retained because the
    // host database call may update state outside the destination buffer.
    void slow_update_monster(MonsterRecord *monster, const std::uint32_t &updateStamp, RecordDatabase &database)
    {
        std::array<std::uint8_t, sizeof(MonsterRecord)> scratch{};
        database.dfaSetBlk(RecordTable::monster);
        database.dfaAcqLock(scratch.data(), scratch.size(), nullptr, 0, 0, 0x0d, 0);
        database.dfaRstBlk();

        if (!monster || monster->slowUpdateStampAt144 == updateStamp)
        {
            return;
        }
        monster->slowUpdateStampAt144 = updateStamp;
        monster->slowStateAt132 = 0xffff;
        if (monster->slowDrainAt14 > 0)
        {
            const auto healthBits = static_cast<std::uint16_t>(static_cast<std::uint16_t>(monster->currentHealthAt18) -
                                                               static_cast<std::uint16_t>(monster->slowDrainAt14));
            std::memcpy(&monster->currentHealthAt18, &healthBits, sizeof healthBits);
            monster->dirty = 1;
        }
        if (monster->currentHealthAt18 < monster->maximumHealthAt104)
        {
            monster->dirty = 1;
            const auto healthBits = static_cast<std::uint16_t>(static_cast<std::uint16_t>(monster->currentHealthAt18) +
                                                               static_cast<std::uint16_t>(monster->regenerationAt130));
            std::memcpy(&monster->currentHealthAt18, &healthBits, sizeof healthBits);
            if (monster->currentHealthAt18 > monster->maximumHealthAt104)
            {
                monster->currentHealthAt18 = monster->maximumHealthAt104;
            }
        }
    }

    // 00424172. Each line becomes the current candidate before a ten-percent stop
    // roll; continuing advances to the next line, so selection is deliberately
    // geometric rather than uniform.
    const char *get_random_name(std::uint32_t textBlockNumber, const char *baseName, RandomNameState &state,
                                TextBlockTable &blocks, RandomSource &random)
    {
        const std::string base = baseName ? baseName : "";
        const auto assign = [&](std::string value)
        {
            if (value.size() > 29)
            {
                value.resize(29);
            }
            state.value.fill('\0');
            std::copy(value.begin(), value.end(), state.value.begin());
        };
        const auto appendWithinLimit = [](std::string &value, std::string_view suffix)
        {
            if (value.size() >= 29)
            {
                return;
            }
            const auto count = std::min<std::size_t>(29 - value.size(), suffix.size());
            value.append(suffix.data(), count);
        };

        const auto block = get_text_block(blocks, textBlockNumber, 0);
        if (!block)
        {
            assign(base);
            return state.value.data();
        }

        std::size_t cursor = 0;
        int lines = 0;
        while (cursor < block->text.size() && lines <= 999)
        {
            ++lines;
            const auto newline = block->text.find('\n', cursor);
            const auto end = newline == std::string::npos ? block->text.size() : newline;
            const std::string_view line(block->text.data() + cursor, end - cursor);

            if (line.size() >= 2 && line[1] == ':')
            {
                const auto payload = line.substr(2);
                switch (line[0])
                {
                case 'A':
                {
                    std::string value = base;
                    value += ' ';
                    appendWithinLimit(value, payload);
                    assign(std::move(value));
                    break;
                }
                case 'B':
                {
                    std::string value(payload.substr(0, 28));
                    value += ' ';
                    appendWithinLimit(value, base);
                    assign(std::move(value));
                    break;
                }
                case 'F':
                    assign(std::string(payload));
                    break;
                case 'N':
                    assign(base);
                    break;
                default:
                    assign(std::string(line));
                    break;
                }
            }
            else
            {
                assign(std::string(line));
            }

            if (random.genrdn(0, 100) < 10)
            {
                break;
            }
            if (newline == std::string::npos)
            {
                cursor = block->text.size();
            }
            else
            {
                cursor = newline + 1;
            }
        }

        // The native 30-byte global is not cleared at entry. An empty block can
        // therefore retain the previous generated name; only an empty state falls
        // back to the supplied base name.
        if (state.value[0] == '\0')
        {
            assign(base);
        }
        return state.value.data();
    }

} // namespace wccmmud
