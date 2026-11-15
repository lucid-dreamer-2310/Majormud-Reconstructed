#include "scheduler_methods.hpp"
#include "equipment_methods.hpp"

#include <cstdint>
#include <new>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>

namespace wccmmud
{

    namespace
    {
        std::int32_t signedWord(std::uint16_t value)
        {
            return value < 0x8000u ? static_cast<std::int32_t>(value) : static_cast<std::int32_t>(value) - 0x10000;
        }

        // Interpret the original signed DWORD without implementation-defined conversion.
        std::int32_t signedDword(std::uint32_t bits)
        {
            return bits <= 0x7fffffffu ? static_cast<std::int32_t>(bits)
                                       : -1 - static_cast<std::int32_t>(0xffffffffu - bits);
        }

        // CW3220MT.DLL _atol at 00415AF8 accumulates decimal digits in ECX with
        // wrapping ADD/LEA, then negates the low DWORD for a leading minus. Its
        // signed-byte class-table index also skips even high bytes before the sign.
        std::int32_t borlandAtol32(const char *value)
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
            if (negative)
            {
                bits = 0u - bits;
            }
            return signedDword(bits);
        }

        // 004221ad keeps each IMUL's low DWORD before signed division.
        std::int32_t multiply32(std::int32_t first, std::int32_t second)
        {
            const auto bits = static_cast<std::uint32_t>(first) * static_cast<std::uint32_t>(second);
            return signedDword(bits);
        }
    } // namespace

    // 004219f9: curusr and credit deduction occur even for inactive terminals.
    void slow_update_characters(CharacterUpdateRuntime &runtime)
    {
        const int savedUser = runtime.currentUser();
        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            runtime.curusr(user);
            runtime.deduct_exempt_credits(user);
            if (is_active_game_user(user, runtime))
            {
                runtime.slow_update_character(user);
            }
        }
        runtime.curusr(savedUser);
    }

    // 00421a3a: toggle once per pass; curusr only for active game users.
    void medium_update_characters(CharacterUpdateState &state, CharacterUpdateRuntime &runtime)
    {
        const int savedUser = runtime.currentUser();
        state.mediumToggle = !state.mediumToggle;
        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, runtime))
            {
                continue;
            }
            runtime.curusr(user);
            runtime.medium_update_character(user);
        }
        runtime.curusr(savedUser);
    }

    // 00421a8d.
    void fast_update_characters(CharacterUpdateRuntime &runtime)
    {
        const int savedUser = runtime.currentUser();
        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, runtime))
            {
                continue;
            }
            runtime.curusr(user);
            runtime.fast_update_character(user);
        }
        runtime.curusr(savedUser);
    }

    // 00422864. This per-player medium tick resets transient chat/movement state,
    // advances the active light, and then runs the ten duration spell slots.
    void medium_update_character(int user, bool castRoomSpellThisPass, MessageCache &messages, RecordDatabase &database,
                                 MediumCharacterRuntime &runtime)
    {
        class Children final : public MediumTickChildren
        {
            public:
                Children(MessageCache &messages, RecordDatabase &database, MediumCharacterRuntime &runtime)
                    : m_messages(messages), m_database(database), m_runtime(runtime)
                {
                }

                const MessageRecord *messageData(std::uint32_t number) override
                {
                    return m_messages.get_message_data(number);
                }

                void removeLogicalFromUser(ItemRecord *item, const char *userName) override
                {
                    remove_logical_from_user(item, userName, m_database, m_runtime);
                }

                void routineSpellUpkeep(int user, PlayerRecord *player, const SpellRecord *spell,
                                        std::int32_t value) override
                {
                    perform_routine_spell_player_upkeep(user, player, spell, value, m_runtime);
                }

                void spellTerminationUpkeep(int user, PlayerRecord *player, const SpellRecord *spell,
                                            std::int32_t value) override
                {
                    perform_spell_termination_player_upkeep(user, player, spell, value, true, m_runtime);
                }

            private:
                MessageCache &m_messages;
                RecordDatabase &m_database;
                MediumCharacterRuntime &m_runtime;
        };

        Children children(messages, database, runtime);
        medium_update_character(user, castRoomSpellThisPass, runtime, children);
    }

    void medium_update_character(int user, bool castRoomSpellThisPass, MediumCharacterRuntime &runtime,
                                 MediumTickChildren &children)
    {
        auto *player = runtime.get_player(user);
        if (!player)
        {
            return;
        }

        const auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (room && castRoomSpellThisPass && room->spellAt600 != 0)
        {
            runtime.roomCastOnUser(user, static_cast<std::uint16_t>(room->spellAt600));
        }

        player->sneakBlockAt6F0 = 0;
        player->pageCountAt6FD = 0;
        player->messageCount4At705 = 0;
        player->messageCount2At704 = 0;
        if (player->encumbrancePercent < 67)
        {
            player->stateAt7C4 = 0;
        }
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0040u);

        if (player->lightItemSlotAt6BA >= 0)
        {
            const auto slot = static_cast<std::size_t>(player->lightItemSlotAt6BA);
            --player->inventoryUses[slot];
            if (player->inventoryUses[slot] == 0)
            {
                auto *item = const_cast<ItemRecord *>(runtime.get_item_data(player->inventoryItems[slot]));
                if (item)
                {
                    if (item->retainAfterUsesAt42A == 0)
                    {
                        children.removeLogicalFromUser(item, player->bbsName);
                        player->inventoryUses[slot] = -2;
                        player->inventoryItems[slot] = 0;
                        player->carriedItemWeight =
                            static_cast<std::uint16_t>(player->carriedItemWeight - item->weightAt2F2);
                    }

                    if (item->destructionMessageAt418 == 0)
                    {
                        // Four native prf calls: the clear-line prefix, the owner line, then the room line.
                        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
                        runtime.append(std::string(item->name) + " is no longer lit!\r");
                        runtime.tell_user(user);
                        runtime.append(std::string(player->name) + "'s " + item->name + " just went out.\r");
                        runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
                    }
                    else if (const auto *message = children.messageData(item->destructionMessageAt418))
                    {
                        if (message->line1[0] != '\0')
                        {
                            runtime.appendItemFormat(message_line(*message, 1), item->name);
                            runtime.append("\r");
                            runtime.tell_user(user);
                        }
                        if (message->line2[0] != '\0')
                        {
                            runtime.appendPlayerItemFormat(message_line(*message, 2), player->name, item->name);
                            runtime.append("\r");
                            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
                        }
                    }
                }
                player->lightItemSlotAt6BA = -1;
            }
            else if (player->itemEffectValueAt6B8 == 0)
            {
                player->itemEffectValueAt6B8 = 2;
            }
            else
            {
                ++player->itemEffectValueAt6B8;
            }
        }

        if (player->itemEffectValueAt6B8 < 2)
        {
            player->itemEffectValueAt6B8 = 0;
            player->lightAtCC = 0;
        }
        else
        {
            --player->itemEffectValueAt6B8;
        }
        if (player->counterAtD2 != 0)
        {
            --player->counterAtD2;
        }

        for (std::size_t slot = 0; slot < 10; ++slot)
        {
            if (player->activeSpells[slot] == 0)
            {
                continue;
            }
            const auto *spell = runtime.get_spell_data(player->activeSpells[slot]);
            if (!spell)
            {
                continue;
            }
            --player->activeSpellRounds[slot];
            children.routineSpellUpkeep(user, player, spell, player->activeSpellValues[slot]);
            if (player->activeSpellRounds[slot] == 0)
            {
                const auto value = player->activeSpellValues[slot];
                player->activeSpells[slot] = 0;
                player->activeSpellValues[slot] = 0;
                children.spellTerminationUpkeep(user, player, spell, value);
            }
            if (runtime.checkKillUser(*player, user))
            {
                return;
            }
        }
    }

    void SlowCharacterRuntime::knockPlayerDown(PlayerRecord &player)
    {
        knock_player_down(-1, &player, *this, *this);
    }

    // 004221ad. This is the per-player slow tick: poison/death, HP and mana
    // recovery, credit expiration, dynamic-stat refresh, and optional prompt.
    void slow_update_character(int user, SlowCharacterRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        if (!player)
        {
            return;
        }
        bool changed = false;
        player->stateAt7C4 = 0;
        runtime.decrementEvilTimers(user);
        const auto oldLegalLevel = get_legal_level(player->legalScore);
        (void)oldLegalLevel; // Native computes this value but never consumes it.
        player->spellCounterAtCE = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->spellCounterAtCE) - 1U);
        player->spellCounterAtD0 = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->spellCounterAtD0) - 1U);

        if (player->spellStateAtBE > 0)
        {
            const bool wasConscious = player->healthAtB0 > 0;
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                           "\x1b[[\x1b[0;33m| \b \b \b \b]");
            runtime.append("You feel ill.\r");
            runtime.tell_user(user);
            runtime.clrprf();
            changed = true;
            player->healthAtB0 = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->healthAtB0) -
                                                           static_cast<std::uint16_t>(player->spellStateAtBE));
            if (wasConscious && player->healthAtB0 < 0)
            {
                // 00422264 passes -1 and this record to 0043c91d, including its colour controls.
                runtime.knockPlayerDown(*player);
            }
            if (runtime.checkKillUser(*player, user))
            {
                return;
            }
        }

        if (player->healthAtB0 <= 0 && player->aidRecoveryAt6A8 == 0)
        {
            player->healthAtB0 = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->healthAtB0) - 1U);
            changed = true;
            if (runtime.checkKillUser(*player, user))
            {
                return;
            }
        }
        else if (player->healthAtB0 <= 0 && player->aidRecoveryAt6A8 != 0)
        {
            player->healthAtB0 = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->healthAtB0) + 1U);
            changed = true;
        }
        else if (player->healthAtB0 != signedWord(player->maximumHitPoints))
        {
            changed = true;
            std::int32_t recovery =
                multiply32(static_cast<std::int32_t>(player->level) + 20, player->effectiveHealth) / 750;
            if (recovery <= 1)
            {
                recovery = 1;
            }
            if (player->dynamicAt7D8 != 0)
            {
                recovery = multiply32(signedWord(player->dynamicAt7D8) + 100, recovery) / 100;
            }
            // 004223bf/004223d6 use signed WORD caps; mana below is zero-extended.
            if (player->healthAtB0 < signedWord(player->maximumHitPoints))
            {
                player->healthAtB0 = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->healthAtB0) +
                                                               static_cast<std::uint16_t>(recovery));
            }
            if (player->healthAtB0 > signedWord(player->maximumHitPoints))
            {
                player->healthAtB0 = static_cast<std::int16_t>(signedWord(player->maximumHitPoints));
            }
            if (player->healthAtB0 > 0)
            {
                player->aidRecoveryAt6A8 = 0;
            }
        }

        if (player->currentMana < static_cast<std::int32_t>(player->maximumMana))
        {
            const auto *profession = runtime.get_class_data(player->classId);
            if (!profession)
            {
                player->currentMana = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->currentMana) + 1U);
            }
            else
            {
                std::int32_t statistic = 0;
                switch (profession->magicType)
                {
                case 1:
                    statistic = player->effectiveIntellect;
                    break;
                case 2:
                    statistic = player->effectiveWillpower;
                    break;
                case 3:
                    statistic =
                        (static_cast<std::int32_t>(player->effectiveWillpower) + player->effectiveIntellect) / 2;
                    break;
                case 4:
                    statistic = player->effectiveCharm;
                    break;
                default:
                    break;
                }
                changed = true;
                std::int32_t recovery = multiply32(multiply32(static_cast<std::int32_t>(player->level) + 20, statistic),
                                                   static_cast<std::int32_t>(profession->magicLevel) + 2) /
                                        1650;
                if (profession->magicType == 5)
                {
                    recovery = 1;
                }
                if (player->dynamicAt7DA != 0)
                {
                    recovery = multiply32(signedWord(player->dynamicAt7DA) + 100, recovery) / 100;
                }
                player->currentMana = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->currentMana) +
                                                                static_cast<std::uint16_t>(recovery));
                if (player->currentMana < 0)
                {
                    player->currentMana = 0;
                }
                if (player->currentMana > static_cast<std::int32_t>(player->maximumMana))
                {
                    player->currentMana = static_cast<std::int16_t>(player->maximumMana);
                }
            }
        }

        runtime.beginMessageBank();
        player->publicValueAt706 = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->publicValueAt706) + 1U);
        bool disconnected = false;
        const auto creditCharge = runtime.creditChargePerTick();
        if (creditCharge > 0 && !runtime.chargeCredits(user, static_cast<std::uint32_t>(creditCharge)) &&
            !runtime.creditExemptionKeyA() && !runtime.creditExemptionKeyB())
        {
            runtime.savePlayer(user);
            runtime.finishCreditSession(user);
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                           "\x1b[[\x1b[1;31m| \b \b \b \b]");
            runtime.append("You have run out of credits for Major Mud.\r");
            runtime.append("\r\x1b[1;30m[\x1b[0mMAJORMUD\x1b[1;30m]\x1b[0m: ");
            runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
            runtime.tell_user(user);
            // The DLL stops polling the global current user, which can differ from
            // the user parameter when this routine is called outside its scheduler.
            runtime.stopPolling(runtime.currentUser());
            auto &host = runtime.userView(user);
            host.substateAt1C = 0x38;
            host.moduleAt18 = runtime.gameModule();
            if (!runtime.suppressDepartureBroadcast(user))
            {
                // Two native prf calls: the clear-line prefix, then "%s just left the Realm.\r".
                runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
                runtime.append(std::string(player->name) + " just left the Realm.\r");
                runtime.tellGame(user, 1, 1, 0xff);
            }
            runtime.rebuildUserIndex();
            disconnected = true;
        }
        runtime.endMessageBank();
        runtime.updateDynamicStats(*player);
        if (changed && !disconnected)
        {
            runtime.prfPrompt(user);
            runtime.tell_user(user);
            runtime.clrprf();
        }
    }

    namespace
    {
        bool validMonster(const MonsterRecord *monster)
        {
            return monster && monster->number != 0 && monster->number != 0xffff;
        }

        MonsterRecord *scheduledMonster(LogicalRecordCache<MonsterRecord> &monsters, std::int32_t index)
        {
            return monsters.memory(static_cast<std::uint16_t>(index));
        }

        void advance(std::int32_t &index, std::int32_t &pending, std::uint32_t maximumSlotIndex)
        {
            // The original INC is a DWORD operation. A corrupted high cursor wraps
            // through 0x80000000 before the following signed comparison.
            index = signedDword(static_cast<std::uint32_t>(index) + 1u);
            // The DLL resets on maximum <= incremented index, so the maximum slot itself
            // is not visited by these three scheduler cursors.
            if (static_cast<std::int64_t>(maximumSlotIndex) <= index)
            {
                index = 0;
                // A tick callback can change this global before the native DWORD DEC.
                pending = signedDword(static_cast<std::uint32_t>(pending) - 1u);
            }
        }
    } // namespace

    // 00421ac7: a negative pending count moves only one step toward zero.
    void slow_update_monsters(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                              MonsterUpdateRuntime &runtime)
    {
        ++state.slowCycle;
        if (state.slowPending < 1)
        {
            ++state.slowPending;
        }
        slow_update_next_monster(state, monsters, runtime);
    }

    // 00421ae2.
    void slow_update_next_monster(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                                  MonsterUpdateRuntime &runtime)
    {
        if (state.slowPending <= 0)
        {
            return;
        }
        auto *monster = scheduledMonster(monsters, state.slowIndex);
        if (validMonster(monster))
        {
            runtime.slow_update_monster(*monster);
        }
        advance(state.slowIndex, state.slowPending, monsters.maximumSlotIndex());
    }

    // 00421b31.
    void medium_update_monsters(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                                MonsterUpdateRuntime &runtime)
    {
        if (state.mediumPending < 1)
        {
            ++state.mediumPending;
        }
        state.mediumMarker = 0;
        medium_update_next_monster(state, monsters, runtime);
    }

    // 00421b4d.
    void medium_update_next_monster(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                                    MonsterUpdateRuntime &runtime)
    {
        if (state.mediumPending <= 0)
        {
            return;
        }
        auto *monster = scheduledMonster(monsters, state.mediumIndex);
        if (validMonster(monster))
        {
            runtime.medium_update_monster(*monster);
        }
        advance(state.mediumIndex, state.mediumPending, monsters.maximumSlotIndex());
    }

    // 00421b9c.
    void fast_update_monsters(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                              MonsterUpdateRuntime &runtime)
    {
        if (state.fastPending < 1)
        {
            ++state.fastPending;
        }
        fast_update_next_monster(state, monsters, runtime);
    }

    // 00421bb1: fast updates additionally require a nonempty owner/name at +0x1a.
    void fast_update_next_monster(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                                  MonsterUpdateRuntime &runtime)
    {
        if (state.fastPending <= 0)
        {
            return;
        }
        auto *monster = scheduledMonster(monsters, state.fastIndex);
        if (validMonster(monster) && monster->ownerName[0] != '\0')
        {
            runtime.fast_update_monster(*monster);
        }
        advance(state.fastIndex, state.fastPending, monsters.maximumSlotIndex());
    }

    namespace
    {
        constexpr std::uint32_t kMonsterFollowingOwner = 0x01;
        constexpr std::uint32_t kMonsterMovedThisTick = 0x02;
        constexpr std::uint32_t kMonsterDazed = 0x08;

        void noteLostOwner(MonsterRecord &monster)
        {
            ++monster.lostOwnerTicksAt124; // native byte arithmetic wraps
            monster.dirty = 1;
        }

        void clearFollowingSpells(MonsterRecord &monster, MonsterTickRuntime &runtime)
        {
            monster.flagsAt128 &= ~kMonsterFollowingOwner;
            for (std::size_t slot = 0; slot < 5; ++slot)
            {
                const auto spellNumber = monster.activeSpells[slot];
                if (spellNumber == 0)
                {
                    continue;
                }
                const auto *spell = runtime.getSpellData(spellNumber);
                if (!spell)
                {
                    monster.dirty = 1;
                    monster.activeSpells[slot] = 0;
                    monster.activeSpellValues[slot] = 0;
                    monster.activeSpellRounds[slot] = 0;
                    continue;
                }
                for (std::size_t ability = 0; ability < 10; ++ability)
                {
                    if (spell->abilityIds[ability] != 6)
                    {
                        continue;
                    }
                    runtime.terminateSpellUpkeep(monster, *spell, monster.activeSpellValues[slot]);
                    monster.dirty = 1;
                    monster.activeSpells[slot] = 0;
                    monster.activeSpellValues[slot] = 0;
                    monster.activeSpellRounds[slot] = 0;
                }
            }
        }
    } // namespace

    // 00421cbc. This is the individual medium tick; the cursor and its three-move
    // budget live in medium_update_monsters/medium_update_next_monster above.
    void medium_update_monster(MonsterRecord *monster, std::int32_t &monstersMovedThisPass, MonsterTickRuntime &runtime)
    {
        if (!monster)
        {
            return;
        }

        for (std::size_t slot = 0; slot < 5; ++slot)
        {
            const auto spellNumber = monster->activeSpells[slot];
            if (spellNumber == 0)
            {
                continue;
            }
            const auto *spell = runtime.getSpellData(spellNumber);
            monster->dirty = 1;
            // Native DEC acts on the low WORD even at -32768.
            monster->activeSpellRounds[slot] = static_cast<std::int16_t>(signedWord(
                static_cast<std::uint16_t>(static_cast<std::uint16_t>(monster->activeSpellRounds[slot]) - 1u)));
            if (!spell)
            {
                continue;
            }
            runtime.routineSpellUpkeep(*monster, *spell, monster->activeSpellValues[slot]);
            if (monster->activeSpellRounds[slot] == 0)
            {
                monster->activeSpells[slot] = 0;
                runtime.terminateSpellUpkeep(*monster, *spell, monster->activeSpellValues[slot]);
            }
        }

        if (monster->currentHealthAt18 < 0)
        {
            const auto reward = monster->experienceRewardAt110;
            const auto number = monster->number;
            const auto room = monster->roomNumber;
            const auto map = monster->mapNumber;
            if (runtime.checkKillMonster(*monster, -1))
            {
                runtime.distributeExperience(-1, reward, -1, number, room, map);
                runtime.killAutocombatAgainstMonster(number);
                return;
            }
        }

        if (monster->ownerName[0] == '\0')
        {
            if (monster->travelDestinationAt88 != 0)
            {
                const int direction = runtime.directionToMonsterCoordinate(monster->travelDestinationAt88,
                                                                           monster->roomNumber, monster->mapNumber);
                if (direction != -1 && !runtime.monsterConfused(*monster))
                {
                    (void)runtime.moveMonster(monster->number, direction, -1, false);
                }
            }
            else if (monster->kindAt12C == 5)
            {
                if ((monster->dirty != 0 || monstersMovedThisPass < 3) &&
                    (monster->flagsAt128 & (kMonsterFollowingOwner | kMonsterMovedThisTick)) == 0)
                {
                    monstersMovedThisPass = signedDword(static_cast<std::uint32_t>(monstersMovedThisPass) + 1u);
                    if (!runtime.monsterConfused(*monster))
                    {
                        const int direction = runtime.pickValidRandomDirection(monster->mapNumber, monster->roomNumber);
                        if (direction != static_cast<std::int16_t>(monster->slowStateAt132))
                        {
                            (void)runtime.moveMonster(monster->number, direction, -1, false);
                        }
                    }
                }
            }
            else if (monster->kindAt12C != 0 && monster->kindAt12C != 2 && monstersMovedThisPass < 3 &&
                     (monster->flagsAt128 & (kMonsterFollowingOwner | kMonsterMovedThisTick)) == 0)
            {
                const int threshold = (100 - static_cast<std::int16_t>(monster->followChanceAt108)) / 2;
                if (runtime.randomInclusive(0, 100) < threshold && !runtime.monsterConfused(*monster))
                {
                    monstersMovedThisPass = signedDword(static_cast<std::uint32_t>(monstersMovedThisPass) + 1u);
                    const int direction = runtime.pickValidRandomDirection(monster->mapNumber, monster->roomNumber);
                    if (direction != static_cast<std::int16_t>(monster->slowStateAt132))
                    {
                        (void)runtime.moveMonster(monster->number, direction, -1, false);
                    }
                }
            }
        }
        monster->flagsAt128 &= ~kMonsterMovedThisTick;
    }

    // 00421f24. Owned monsters periodically follow their exact owner name. Sixteen
    // failed observations detach ordinary pets; kind 0x25 is retired instead.
    void fast_update_monster(MonsterRecord *monster, MonsterTickRuntime &runtime)
    {
        if (!monster)
        {
            return;
        }

        if ((monster->flagsAt128 & kMonsterDazed) != 0)
        {
            // Native DEC writes the low WORD before the signed expiration test.
            monster->dazeRoundsAt168 = static_cast<std::int16_t>(
                signedWord(static_cast<std::uint16_t>(static_cast<std::uint16_t>(monster->dazeRoundsAt168) - 1u)));
            if (monster->dazeRoundsAt168 < 1)
            {
                monster->flagsAt128 &= ~kMonsterDazed;
                runtime.tellRoomMonsterRose(*monster);
            }
        }
        if (monster->ownerName[0] == '\0')
        {
            return;
        }

        const int ownerUser = runtime.exactUserNumber(monster->ownerName);
        if (ownerUser == -1)
        {
            noteLostOwner(*monster);
        }
        else
        {
            auto *owner = runtime.getPlayer(ownerUser);
            const bool ownerHidden = owner && (owner->movementBlockAt5F6 != 0 || (owner->flagsAt6F4 & 0x04) != 0);
            const bool cannotPursue =
                !owner || owner->roomNumber == monster->roomNumber ||
                (ownerHidden && !runtime.monsterHasAbility(57, *monster)) || (owner->flagsAt6F4 & 0x40) != 0 ||
                owner->mapNumber != monster->mapNumber ||
                ((monster->flagsAt128 & kMonsterFollowingOwner) == 0 &&
                 runtime.randomInclusive(0, 100) >= static_cast<std::int16_t>(monster->followChanceAt108));

            if (cannotPursue)
            {
                if (owner && owner->roomNumber != monster->roomNumber)
                {
                    noteLostOwner(*monster);
                }
            }
            else
            {
                const int direction =
                    runtime.directionToPlayerCoordinate(ownerUser, monster->roomNumber, monster->mapNumber);
                if (direction == -1)
                {
                    noteLostOwner(*monster);
                }
                else if (!runtime.monsterConfused(*monster) &&
                         !runtime.moveMonster(monster->number, direction, -1, false))
                {
                    noteLostOwner(*monster);
                }
            }
        }

        if (monster->lostOwnerTicksAt124 <= 15)
        {
            return;
        }
        if (monster->kindAt12C == 0x25)
        {
            runtime.retireMonster(*monster, true);
            return;
        }

        monster->dirty = 1;
        monster->lostOwnerTicksAt124 = 0;
        monster->ownerName[0] = '\0';
        if ((monster->flagsAt128 & kMonsterFollowingOwner) != 0)
        {
            clearFollowingSpells(*monster, runtime);
        }
    }

    // 00421776: allocate zeroed batches of 100 nodes and detach the first free node.
    KickNode *allocate_kick(KickQueue &queue)
    {
        if (!queue.freeList)
        {
            try
            {
                auto allocation = std::make_unique<KickNode[]>(100);
                for (std::size_t index = 0; index < 99; ++index)
                {
                    allocation[index].next = &allocation[index + 1];
                }
                auto *first = allocation.get();
                queue.allocations.push_back(std::move(allocation));
                queue.freeList = first;
            }
            catch (const std::bad_alloc &)
            {
                return nullptr;
            }
        }
        auto *node = queue.freeList;
        queue.freeList = node->next;
        node->next = nullptr;
        return node;
    }

    // 004217d2.
    void recycle_kick(KickNode *node, KickQueue &queue)
    {
        if (!node)
        {
            return;
        }
        node->next = queue.freeList;
        queue.freeList = node;
    }

    // 004217ec: callback runs before the saved node's possibly changed next link is
    // installed as the new head. At most 1000 due nodes execute per call.
    void perform_kicks(KickQueue &queue)
    {
        int performed = 0;
        while (queue.head && queue.head->deadline <= queue.currentTick && performed < 1000)
        {
            auto *node = queue.head;
            ++performed;
            if (node->callback)
            {
                node->callback();
            }
            queue.head = node->next;
            recycle_kick(node, queue);
        }
    }

    // 00421831: unsigned deadline addition wraps. Equal deadlines insert after the
    // first equal node but before any later equal nodes.
    void my_rtkick(std::int32_t delay, KickCallback callback, KickQueue &queue)
    {
        auto *node = allocate_kick(queue);
        if (!node)
        {
            return;
        }
        node->deadline = queue.currentTick + static_cast<std::uint32_t>(delay);
        node->callback = callback;
        node->next = nullptr;
        if (!queue.head)
        {
            queue.head = node;
            return;
        }
        if (node->deadline < queue.head->deadline)
        {
            node->next = queue.head;
            queue.head = node;
            return;
        }
        auto *cursor = queue.head;
        auto *previous = queue.head;
        while (cursor && cursor->deadline < node->deadline)
        {
            previous = cursor;
            cursor = cursor->next;
        }
        node->next = previous->next;
        previous->next = node;
    }

    // 004213f8. At most twenty-two occupied monster slots are examined. The first
    // threshold above a per-monster roll broadcasts the text after its first space.
    void perform_random_event(std::int32_t gate, const std::vector<std::uint8_t> &shuffledUsers, PlayerRecords &players,
                              RoomRecords &rooms, MonsterRecords &monsters, TextBlockTable &blocks,
                              GameSessions &sessions, RandomSource &random, RoomBroadcast &output,
                              RandomEventDiagnostics &diagnostics, TextBlockBufferPool &buffers)
    {
        // 004213f8 acquires even when the gate rejects. The same mutable record
        // survives every lookup and retains strtok's NUL writes when returned.
        struct ReturnBuffer
        {
                TextBlockRecord *record;
                TextBlockBufferPool &pool;

                ~ReturnBuffer()
                {
                    release_text_block_buffer(record, pool);
                }
        } scratch{acquire_text_block_buffer(buffers), buffers};

        if (gate >= 95)
        {
            return;
        }
        std::int32_t examined = 0;
        for (int order = 0; order < sessions.terminalCount(); ++order)
        {
            if (static_cast<std::size_t>(order) >= shuffledUsers.size())
            {
                return;
            }
            const int user = shuffledUsers[order];
            if (!is_active_game_user(user, sessions))
            {
                continue;
            }
            const auto *player = players.get_player(user);
            if (!player)
            {
                continue;
            }
            auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
            if (!room)
            {
                continue;
            }
            for (std::size_t slot = 0; slot < 15; ++slot)
            {
                const auto number = room->monsterIds[slot];
                if (number == 0)
                {
                    continue;
                }
                const auto *monster = monsters.get_monster_data(number);
                if (!monster)
                {
                    diagnostics.internalError("Removing monster?", -1);
                    room->monsterIds[slot] = 0;
                    room->dirty = 1;
                }
                else
                {
                    const auto *known = monsters.get_known_monster_data(monster->templateId);
                    if (known && known->randomEventTextAt19C != 0)
                    {
                        if (get_text_block_into(blocks, known->randomEventTextAt19C, 0, scratch.record))
                        {
                            const auto roll = random.genrdn(0, 100);
                            auto *token = std::strtok(scratch.record->encodedText, "\r\n");
                            int lines = 0;
                            while (token && lines < 30)
                            {
                                ++lines;
                                if (borlandAtol32(token) > roll)
                                {
                                    token = std::strchr(token, ' ');
                                    if (!token)
                                    {
                                        break;
                                    }
                                    ++token;
                                    output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
                                    output.append(token);
                                    output.append("\r");
                                    output.tell_room(player->mapNumber, player->roomNumber, -1, -1, 0, 1, 1, 0xff);
                                    return;
                                }
                                // Native fetches token 31 before testing the cap.
                                token = std::strtok(nullptr, "\r\n");
                            }
                        }
                    }
                }
                const auto oldCount = examined++;
                if (oldCount > 20)
                {
                    return;
                }
            }
        }
    }

    // 004215f6. This is the slow scheduler's complete orchestration, including
    // direction-alias randomization and adaptive database-write budget.
    void background_slow(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                         LogicalRecordCache<MonsterRecord> &monsters, CacheWriteStatistics &writes,
                         RestockState &restocks, BackgroundRuntime &updates, RestockRuntime &restockRuntime,
                         RandomSource &random, RoomBroadcast &output, RandomEventDiagnostics &diagnostics,
                         DirectionAliasRuntime &aliases, PlayerRecords &players, RoomRecords &rooms, ShopRecords &shops,
                         MonsterRecords &monsterRecords, TextBlockTable &blocks)
    {
        updates.checkpointPhase(5);
        shuffle_mappings([&updates] { return updates.terminalCount(); }, state.shuffledUsers, random);
        slow_update_characters(updates);
        slow_update_monsters(state.monsters, monsters, updates);
        slow_restock_tick(state.slowRestockCounter, restocks, shops, restockRuntime);
        randomize_direction_aliases(random, aliases);
        perform_random_event(random.genrdn(0, 100), state.shuffledUsers, players, rooms, monsterRecords, blocks,
                             updates, random, output, diagnostics, state.textBuffers);
        // 00421686..004216ba use JLE/JGE on signed DWORDs. Keep the
        // storage unsigned so native ADD/SUB still wrap at 32 bits.
        if (signedDword(writes.attempts) > 50)
        {
            if (signedDword(state.databaseWritesPerCycle) < 10000)
            {
                state.databaseWritesPerCycle += 50;
            }
        }
        else if (signedDword(writes.attempts) < 10 &&
                 signedDword(state.databaseWritesPerCycle) > signedDword(state.minimumDatabaseWritesPerCycle))
        {
            state.databaseWritesPerCycle -= 50;
        }
        writes.attempts = 0;
        my_rtkick(delay, self, state.kicks);
        updates.checkpointPhase(11);
    }

    // 004216e6.
    void background_medium(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                           LogicalRecordCache<MonsterRecord> &monsters, BackgroundRuntime &runtime)
    {
        runtime.checkpointPhase(6);
        medium_update_characters(state.characters, runtime);
        medium_update_monsters(state.monsters, monsters, runtime);
        runtime.emulate_users();
        my_rtkick(delay, self, state.kicks);
        runtime.checkpointPhase(11);
    }

    // 00421719: the host scheduler is used both before initialization and for the
    // recurring fast callback; the private kick queue advances only in the latter.
    void background_fast(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                         LogicalRecordCache<MonsterRecord> &monsters, BackgroundRuntime &runtime)
    {
        if (!state.systemCycle || (state.systemCycle->flags & 1) == 0)
        {
            runtime.rtkick(delay, self);
            return;
        }
        runtime.checkpointPhase(7);
        ++state.kicks.currentTick;
        perform_kicks(state.kicks);
        fast_update_characters(runtime);
        fast_update_monsters(state.monsters, monsters, runtime);
        runtime.rtkick(delay, self);
        runtime.checkpointPhase(11);
        state.systemCycle->flags &= ~std::uint32_t{1};
    }

    // 004218b7.
    void background_monster_create(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                                   BackgroundRuntime &runtime, MonsterCreationRuntime &creationRuntime)
    {
        runtime.checkpointPhase(9);
        create_monsters(state.monsterCreation, creationRuntime);
        my_rtkick(delay, self, state.kicks);
        runtime.checkpointPhase(11);
    }

    // 004218e0.
    void background_other(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                          BackgroundRuntime &runtime)
    {
        runtime.checkpointPhase(8);
        runtime.save_characters();
        my_rtkick(delay, self, state.kicks);
        runtime.checkpointPhase(11);
    }

    // 00421909: a negative pending count advances one step toward zero.
    void background_save_buffers(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                                 BackgroundRuntime &runtime)
    {
        runtime.checkpointPhase(10);
        if (state.saveBufferPending < 1)
        {
            ++state.saveBufferPending;
        }
        runtime.save_next_buffer();
        my_rtkick(delay, self, state.kicks);
        runtime.checkpointPhase(11);
    }

    // 00421941.
    void background_inactivity(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                               InactivityRuntime &runtime)
    {
        const int savedUser = runtime.currentUser();
        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            if (!is_present_game_user(user, runtime))
            {
                continue;
            }
            runtime.curusr(user);
            if ((runtime.sessionFlags(user) & 0x20) == 0 || runtime.inactivityMarker(user) != 0)
            {
                runtime.addSessionFlags(user, 0x20);
                continue;
            }
            runtime.setCurrentSubstateIfAvailable(0x38);
            runtime.setMessageBank();
            runtime.byeNow(0x50);
            runtime.resetMessageBank();
            runtime.rebuildUserIndex();
        }
        runtime.curusr(savedUser);
        my_rtkick(delay, self, state.kicks);
    }

    // 0042122f. The random roll changes only the ordering of the ordinary
    // autocombat and monster-aggression passes.
    void background_energy(const std::int32_t &delay, KickCallback self, KickQueue &kicks,
                           LogicalRecordCache<MonsterRecord> &monsters, AutocombatState &combat,
                           const std::vector<std::uint8_t> &shuffledUsers, PlayerRecords &players,
                           GameSessions &sessions, RandomSource &random, EnergyBackgroundRuntime &runtime)
    {
        runtime.checkpointPhase(4);

        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (is_active_game_user(user, sessions))
            {
                energy_update_character(user, players, combat, runtime);
            }
        }
        for (std::uint32_t slot = 0; slot < monsters.maximumSlotIndex(); ++slot)
        {
            auto *monster = monsters.memory(static_cast<std::uint16_t>(slot));
            if (validMonster(monster))
            {
                energy_update_monster(*monster);
            }
        }

        do_backstab_autocombat(combat, players, sessions, runtime);
        if (random.genrdn(0, 100) < 60)
        {
            do_autocombat(combat, players, sessions, runtime);
            update_monster_aggression(shuffledUsers, combat, runtime);
        }
        else
        {
            update_monster_aggression(shuffledUsers, combat, runtime);
            do_autocombat(combat, players, sessions, runtime);
        }

        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, sessions))
            {
                continue;
            }
            auto *player = players.get_player(user);
            if (!player)
            {
                continue;
            }
            player->flagsAt700 |= 0x0004U;
            if ((player->flagsAt7C8 & 0x0008U) != 0)
            {
                player->flagsAt6F4 |= 0x8000U;
                player->flagsAt7C8 &= 0xfff7U;
            }
            else
            {
                player->flagsAt6F4 &= 0x7fffU;
            }
        }

        my_rtkick(delay, self, kicks);
        runtime.checkpointPhase(11);
    }

} // namespace wccmmud
