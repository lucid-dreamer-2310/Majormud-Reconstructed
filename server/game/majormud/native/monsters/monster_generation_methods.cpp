#include "monster_generation_methods.hpp"
#include "direction_aliases.hpp"

#include "support_methods.hpp"
#include "utility_methods.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

namespace wccmmud
{
    namespace
    {
        std::int32_t signedDword(std::uint32_t value)
        {
            const auto signedValue = static_cast<std::int64_t>(value) - ((value & 0x80000000u) ? 0x100000000LL : 0LL);
            return static_cast<std::int32_t>(signedValue);
        }

        const MonsterQuickReference &liveQuickReference(const MonsterQuickReferenceState &state, std::int32_t index)
        {
            // Native reads 004790F0 again for each field. A positive index beyond
            // the owned table requires an external mapped-heap provider.
            if (index < 0 || index >= static_cast<std::int32_t>(state.entries.size()))
            {
                throw std::runtime_error("Monster quick-reference native heap read requires a mapped provider");
            }
            const auto *table = state.tableBinding ? state.tableBinding : state.entries.data();
            return table[index];
        }

        constexpr std::string_view promptPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[1;33m| \b \b \b \b]";
        constexpr std::string_view greenPrefix = "\x1b[[\x1b[0;32m| \b \b \b \b]";

        std::uint32_t randomCurrency(std::uint32_t maximum, MonsterGenerationRuntime &runtime)
        {
            if (maximum == 0)
            {
                return 0;
            }
            return static_cast<std::uint32_t>(runtime.lngrnd(0, static_cast<std::int32_t>(maximum + 1u)));
        }

        void logInsertRetry(const MonsterRecord &pending, int pass, RecordDatabase &database,
                            MonsterGenerationRuntime &runtime)
        {
            runtime.logMonsterGeneration("Failed to insert monster " + std::to_string(pending.number) + " (" +
                                         pending.name + ") Pass " + std::to_string(pass) + "\n");

            MonsterRecord collision{};
            if (!database.dfaAcqLock(&collision, sizeof collision, &pending.number, sizeof pending.number, 0, 5, 0))
            {
                return;
            }

            database.dfaSetBlk(RecordTable::knownMonster);
            KnownMonsterRecord owner{};
            if (database.dfaAcqLock(&owner, sizeof owner, &collision.templateId, sizeof collision.templateId, 0, 5, 0))
            {
                // MMLog("\t\t%s currently owns Active Number %s\n", spr("%lu", owner number), owner name): the original
                // passes the number first, so it fills the first %s.
                runtime.logMonsterGeneration("\t\t" + std::to_string(owner.number) + " currently owns Active Number " +
                                             std::string(owner.name) + "\n");
            }
            else
            {
                runtime.logMonsterGeneration("\t\t(" + std::to_string(collision.templateId) +
                                             ") Not found in Known Dat\n");
            }
            database.dfaRstBlk();
        }

        int chooseArrivalDirection(const RoomRecord &room, MonsterGenerationRuntime &runtime)
        {
            int selected = -1;
            for (int direction = 0; direction < 8; ++direction)
            {
                if (room.exitRooms[direction] == 0 || room.exitTypes[direction] != 0)
                {
                    continue;
                }
                if (selected == -1)
                {
                    selected = direction;
                }
                else if (runtime.genrdn(1, 10) > 5)
                {
                    selected = direction;
                }
            }
            return selected;
        }

        std::string arrivalLocation(int direction)
        {
            if (direction == -1)
            {
                return "nowhere";
            }
            return "the " + std::string(direction_name(static_cast<std::size_t>(direction)));
        }

        void appendArrival(const MonsterRecord &monster, const KnownMonsterRecord &known, int direction,
                           MessageCache &messages, MonsterGenerationRuntime &runtime)
        {
            runtime.append(promptPrefix);

            if (known.movementMessageAtB8 == 0)
            {
                std::string text = monster.name;
                text += greenPrefix;
                text += direction == -1 ? " just arrived from nowhere.\r" : " just arrived from the ";
                if (direction != -1)
                {
                    text += direction_name(static_cast<std::size_t>(direction));
                    text += ".\r";
                }
                runtime.append(text);
                return;
            }

            const auto *message = messages.get_message_data(known.movementMessageAtB8);
            if (!message)
            {
                std::string text = monster.name;
                text += greenPrefix;
                text += direction == -1 ? " moves into the room from nowhere.\r" : " moves into the room from the ";
                if (direction != -1)
                {
                    text += direction_name(static_cast<std::size_t>(direction));
                    text += ".\r";
                }
                runtime.append(text);
                return;
            }

            const auto pattern = message_line(*message, 1);
            if (pattern.empty())
            {
                return;
            }

            const auto location = arrivalLocation(direction);
            if (known.descriptionTextAt124 == 0)
            {
                runtime.appendMonsterArrivalFormat(pattern, location, monster.name);
            }
            else
            {
                std::string decoratedName = monster.name;
                decoratedName += greenPrefix;
                runtime.appendMonsterArrivalFormat(pattern, decoratedName, location);
            }
            runtime.append("\r");
        }
    } // namespace

    std::uint32_t MonsterGenerationRuntime::generationUniqueNumber(UniqueMonsterNumberState &state,
                                                                   RecordDatabase &database)
    {
        return get_unique_active_monster_number(state, database, *this);
    }

    const char *MonsterGenerationRuntime::generationRandomName(std::uint32_t textBlock, const char *baseName,
                                                               RandomNameState &state, TextBlockTable &blocks)
    {
        return get_random_name(textBlock, baseName, state, blocks, *this);
    }

    bool MonsterGenerationRuntime::generationAddLogical(ItemRecord *item, std::uint32_t monster,
                                                        RecordDatabase &database)
    {
        return add_logical_to_monster(item, monster, database, *this);
    }

    int MonsterGenerationRuntime::generationAddToRoom(RoomRecord *room, std::uint32_t roomNumber, std::uint32_t map,
                                                      std::uint32_t monster)
    {
        return add_monster_to_room(room, roomNumber, map, monster, *this);
    }

    void MonsterGenerationRuntime::generationEntryMovement(std::uint32_t roomNumber, std::uint32_t map)
    {
        display_entry_movement(0x0b, roomNumber, map, *this, *this);
    }

    void MonsterGenerationRuntime::generationCreateSpell(std::uint32_t spell, const KnownMonsterRecord &known,
                                                         MonsterRecord &active)
    {
        dispatch_monster_spell(spell, 1, known, active, -1, nullptr, *this, *this);
    }

    // 00424361.
    std::uint32_t generate_monster(std::uint32_t roomNumber, std::uint32_t mapNumber, std::int32_t group,
                                   std::uint32_t explicitMonsterNumber, std::uint32_t minimumGeneration,
                                   std::uint32_t maximumGeneration, int sourceUser, std::uint8_t sourceFlag,
                                   bool bypassLimits, MonsterGenerationState &state,
                                   const MonsterQuickReferenceState &quickReferences,
                                   const MonsterGenerationSettings &settings, RecordDatabase &database,
                                   TextBlockTable &textBlocks, MessageCache &messages,
                                   MonsterGenerationRuntime &runtime)
    {
        if (maximumGeneration == 0 && explicitMonsterNumber == 0)
        {
            return 0;
        }
        if (state.recoveryInProgress != 0)
        {
            return 0;
        }

        auto *room = runtime.get_room_data(roomNumber, mapNumber);
        if ((!room || (room->regenerationCountAt606 >= static_cast<std::uint8_t>(room->maximumRegenerationAt55C) &&
                       (explicitMonsterNumber == 0 || explicitMonsterNumber != room->entryMonsterAt5C8))) &&
            !bypassLimits)
        {
            return 0;
        }

        // Native bypass mode proceeds with a null room pointer and faults here.
        // TODO: fix (native behavior): validate the room even when bypassLimits is true.
        bool hasEmptySlot = false;
        for (const auto number : room->monsterIds)
        {
            if (number == 0)
            {
                hasEmptySlot = true;
                break;
            }
        }
        if (!hasEmptySlot)
        {
            return 0;
        }

        if (room->roomType != 2 && !bypassLimits && room->lastKilledMinutesAt562 != 0 &&
            (explicitMonsterNumber == 0 || explicitMonsterNumber != room->entryMonsterAt5C8))
        {
            auto current = runtime.minutesSinceCycle(runtime.now());
            if (current < settings.cycleStartMinutes)
            {
                current = static_cast<std::uint16_t>(current + 1440u);
            }
            if (current >= room->lastKilledMinutesAt562)
            {
                const auto delay = room->regenerationDelayAt5BC != 0
                                       ? static_cast<std::uint16_t>(room->regenerationDelayAt5BC)
                                       : settings.defaultRegenerationDelay;
                if (static_cast<std::uint16_t>(current - delay) <= room->lastKilledMinutesAt562)
                {
                    return 0;
                }
            }
        }

        // TODO: fix (native behavior): this DLL stack slot is never initialized
        // when the room has no areaRecoveryRoomAt5C4. Its later comparison reads
        // stale stack bytes. This user-authorized correction initializes the C++
        // local; it does not reproduce the DLL's unspecified stack contents.
        RoomRecord *areaRecoveryRoom = nullptr;
        if (room->areaRecoveryRoomAt5C4 != 0 &&
            (explicitMonsterNumber == 0 || explicitMonsterNumber != room->entryMonsterAt5C8))
        {
            areaRecoveryRoom = runtime.get_room_data(room->areaRecoveryRoomAt5C4, mapNumber);
            if (!areaRecoveryRoom)
            {
                room->areaRecoveryRoomAt5C4 = 0;
                room->dirty = 1;
            }
            else
            {
                if (areaRecoveryRoom->areaRecoveryStateAt5C0 >= areaRecoveryRoom->areaMaximumAt5BE && !bypassLimits)
                {
                    return 0;
                }
                room = runtime.get_room_data(roomNumber, mapNumber);
            }
        }

        MonsterRecord monster{};
        monster.lastAttackerUserAt12E = 0xffff;

        KnownMonsterRecord *known = nullptr;
        if (explicitMonsterNumber != 0)
        {
            if (explicitMonsterNumber == room->entryMonsterAt5C8 && (room->flagsAt564 & 8u) != 0)
            {
                return 0;
            }
            known = runtime.knownMonsterForUpdate(explicitMonsterNumber);
        }
        else
        {
            std::int32_t selected = -1;
            bool stop = false;
            for (std::int32_t index = 0; index < signedDword(quickReferences.count) && !stop; ++index)
            {
                if (group != -1 && liveQuickReference(quickReferences, index).group != group)
                {
                    continue;
                }
                if (minimumGeneration != 0 && liveQuickReference(quickReferences, index).generation < minimumGeneration)
                {
                    continue;
                }
                if (maximumGeneration != 0 && liveQuickReference(quickReferences, index).generation > maximumGeneration)
                {
                    continue;
                }
                if (selected == -1)
                {
                    selected = index;
                    continue;
                }
                const auto roll = runtime.genrdn(1, 100);
                if (roll < 30)
                {
                    selected = index;
                }
                else if (roll >= 99)
                {
                    stop = true;
                }
            }
            if (selected == -1)
            {
                if (settings.generationDiagnostics)
                {
                    database.shocst("Check mongen stats",
                                    "Room: " + std::to_string(roomNumber) + ", Map: " + std::to_string(mapNumber));
                }
                return 0;
            }
            known = runtime.knownMonsterForUpdate(liveQuickReference(quickReferences, selected).number);
        }

        if (!known)
        {
            return 0;
        }
        if (settings.combatRoomPolicy == 2 && (known->groupAt54 == 5 || known->groupAt54 == 0x25))
        {
            return 0;
        }

        if (known->gameLimitAtA6 != 0)
        {
            if (known->activeAtA8 >= known->gameLimitAtA6)
            {
                return 0;
            }
            if (known->gameLimitAtA6 == 1 && known->dateKilledAtB4 != 0 && known->timeKilledAtB6 != 0 &&
                known->regenerationGroupAtB2 != 0)
            {
                const auto killedDate = runtime.compactDate(known->dateKilledAtB4);
                const auto currentTime = runtime.now();
                const auto currentDate = runtime.compactDate(runtime.today());
                GameMinuteDifferenceTrace minuteTrace(
                    runtime, runtime.currentUser(),
                    [&] { return settings.generationDiagnostics && runtime.diagnosticForCurrentUser(); },
                    [&] { return runtime.currentUser(); });
                const auto elapsed =
                    calc_minutes_difference(currentDate, currentTime, killedDate, known->timeKilledAtB6, &minuteTrace);
                const auto base = static_cast<std::uint32_t>(known->regenerationGroupAtB2) * 60u;
                const auto jitter =
                    runtime.lngrnd(0, static_cast<std::int32_t>(base >> 2)) - static_cast<std::int32_t>(base >> 3);
                if (elapsed < static_cast<std::uint32_t>(static_cast<std::int32_t>(base) + jitter))
                {
                    return 0;
                }
            }
            ++known->activeAtA8;
            known->dirtyAt1BC = 1;
        }

        monster.number = runtime.generationUniqueNumber(state.uniqueNumbers, database);
        if (monster.number == 0)
        {
            if (known->gameLimitAtA6 != 0)
            {
                --known->activeAtA8;
            }
            return 0;
        }

        monster.templateId = known->number;
        monster.levelAt08 = known->levelAt58;
        monster.mapNumber = mapNumber;
        monster.roomNumber = roomNumber;
        monster.generatedRoomAt120 = roomNumber;
        monster.slowDrainAt14 = 0;
        monster.energyAt16 = known->energyAt7A;
        monster.currentHealthAt18 = known->maximumHitPointsAt78;
        monster.regenerationAt130 = known->hitPointRegenerationAt7C;
        monster.templateWordAt134 = known->activeWordAt1B0;
        monster.templateWordAt136 = known->activeWordAt1B2;
        monster.templateByteAt138 = known->activeByteAt1B4;
        monster.templateDwordAt13C = known->activeDwordAt1B8;
        monster.travelDestinationAt88 = 0;
        monster.experienceRewardAt110 = known->experienceAt74;
        // Original 004247A6/AA/B1/B5 copies known +0x68 to active +0x10A
        // and known +0x6A to active +0x10C, despite provisional field names.
        monster.armorAt10A = known->damageResistanceAt68;
        monster.defenseRatingAt10C = known->armorAt6A;
        monster.templateValueAt8C = known->unknown0b0;
        monster.maximumHealthAt104 = known->maximumHitPointsAt78;
        monster.stateAt106 = static_cast<std::int16_t>(known->alignmentAtAE);
        monster.followChanceAt108 = known->followAt6E;
        monster.energyAt114 = known->energyAt7A;
        monster.kindAt12C = static_cast<std::uint16_t>(known->groupAt54);
        monster.movementRoleAt148 = static_cast<std::int16_t>(known->typeAtAA);
        monster.generatedTimeAt16A = runtime.now();
        monster.equipmentAtAC = known->unknownAt60;
        monster.equipmentAtB0 = known->weaponNumberAt64;

        monster.runicAtF0 = randomCurrency(known->runicAt108, runtime);
        monster.platinumAtF4 = randomCurrency(known->platinumAt10C, runtime);
        monster.goldAtF8 = randomCurrency(known->goldAt110, runtime);
        monster.silverAtFC = randomCurrency(known->silverAt114, runtime);
        monster.copperAt100 = randomCurrency(known->copperAt118, runtime);

        for (std::size_t slot = 0; slot < 10; ++slot)
        {
            monster.previousRoomsAt38[slot] = 0;
            monster.equipmentAtB4[slot] = 0;
            monster.equipmentUsesAtDC[slot] = 0;

            if (known->itemNumbersAtC0[slot] == 0)
            {
                continue;
            }
            if (known->gameLimitAtA6 == 0 || known->dateKilledAtB4 != 0)
            {
                const auto roll = runtime.genrdn(1, 100);
                // The native percentage BYTE is read after the RNG callback.
                if (roll > known->itemDropPercentAtFC[slot])
                {
                    continue;
                }
            }

            // Native reloads the number after RNG, even when it changed to zero.
            auto *item = runtime.itemForUpdate(known->itemNumbersAtC0[slot]);
            if (!item || !runtime.generationAddLogical(item, monster.number, database))
            {
                continue;
            }
            // These reads follow both provider calls; ownership may refer to the
            // earlier returned item while equipment records a later known ID.
            monster.equipmentAtB4[slot] = known->itemNumbersAtC0[slot];
            monster.equipmentUsesAtDC[slot] = known->itemUsesAtE8[slot];
        }

        for (std::size_t slot = 0; slot < 5; ++slot)
        {
            monster.activeSpells[slot] = 0;
            monster.activeSpellValues[slot] = 0;
            monster.activeSpellRounds[slot] = 0;
        }

        std::strcpy(monster.ownerName, "");
        if (sourceUser != -1)
        {
            if (const auto *owner = get_player_name(sourceUser, runtime))
            {
                // TODO: fix (native behavior): strcpy can overflow ownerName when
                // the host returns a name longer than the 29-byte record field.
                std::strcpy(monster.ownerName, owner);
                monster.attackBlockAt116 = sourceFlag;
            }
        }

        if (known->descriptionTextAt124 == 0)
        {
            // TODO: fix (native behavior): the known-monster name is copied with
            // unbounded strcpy into the 30-byte active-monster field.
            std::strcpy(monster.name, known->name);
        }
        else if (const auto *randomName = runtime.generationRandomName(known->descriptionTextAt124, known->name,
                                                                       state.randomName, textBlocks))
        {
            std::strncpy(monster.name, randomName, sizeof monster.name - 1);
            monster.name[sizeof monster.name - 1] = '\0';
        }

        database.dfaSetBlk(RecordTable::monster);
        bool inserted = database.dfaInsertDup(&monster, sizeof monster);
        for (int pass = 0; !inserted && pass < 4; ++pass)
        {
            // TODO: fix (native behavior): logical item owners retain the first
            // allocated number when an insertion retry changes monster.number.
            monster.number = runtime.generationUniqueNumber(state.uniqueNumbers, database);
            logInsertRetry(monster, pass, database, runtime);
            inserted = database.dfaInsertDup(&monster, sizeof monster);
        }
        database.dfaRstBlk();
        if (!inserted)
        {
            // TODO: fix (native behavior): the known record's active count and any
            // logical item owners added above are not rolled back on this failure.
            database.internal_error("Failedtoinsertmonster", -1);
            return 0;
        }

        if (runtime.generationAddToRoom(room, roomNumber, mapNumber, monster.number) == -1)
        {
            // TODO: fix (native behavior): the inserted monster, known active
            // count, and item-owner records are left behind for cleanup recovery.
            runtime.logMonsterGeneration("Failed to add monster to room - will recover at cleanup");
            state.recoveryRequired = 1;
            return 0;
        }

        if (room->entryMonsterAt5C8 == known->number)
        {
            room->flagsAt564 |= 8u;
        }
        else
        {
            if (areaRecoveryRoom != nullptr)
            {
                areaRecoveryRoom = runtime.get_room_data(room->areaRecoveryRoomAt5C4, mapNumber);
                if (areaRecoveryRoom)
                {
                    ++areaRecoveryRoom->areaRecoveryStateAt5C0;
                    areaRecoveryRoom->dirty = 1;
                }
                room = runtime.get_room_data(roomNumber, mapNumber);
            }
            ++room->regenerationCountAt606;
        }
        room->dirty = 1;

        const auto arrivalDirection = chooseArrivalDirection(*room, runtime);
        appendArrival(monster, *known, arrivalDirection, messages, runtime);
        runtime.tell_room(mapNumber, roomNumber, -1, -1, 0, 1, 1, 0xff);
        runtime.clrprf();
        runtime.generationEntryMovement(roomNumber, mapNumber);

        if (known->createSpellAt1BE != 0)
        {
            if (auto *active = runtime.activeMonsterForUpdate(monster.number))
            {
                runtime.generationCreateSpell(known->createSpellAt1BE, *known, *active);
            }
        }
        return monster.number;
    }

} // namespace wccmmud
