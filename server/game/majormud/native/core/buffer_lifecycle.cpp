#include "buffer_lifecycle.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::size_t index(BufferFamily family)
        {
            return static_cast<std::size_t>(family);
        }

        std::int32_t maximum(BufferFamily family, const BufferLimits &limits)
        {
            switch (family)
            {
            case BufferFamily::room:
                return limits.rooms;
            case BufferFamily::monster:
                return limits.monsters;
            case BufferFamily::knownMonster:
                return limits.knownMonsters;
            case BufferFamily::item:
                return limits.items;
            case BufferFamily::spell:
                return limits.spells;
            case BufferFamily::profession:
                return limits.classes;
            case BufferFamily::race:
                return limits.races;
            case BufferFamily::shop:
                return limits.shops;
            case BufferFamily::bankbook:
                return limits.bankbooks;
            case BufferFamily::message:
                return limits.messages;
            case BufferFamily::gang:
                return limits.gangs;
            case BufferFamily::player:
            case BufferFamily::count:
                return 0;
            }
            return 0;
        }

        std::int32_t signedBits(std::uint32_t bits)
        {
            std::int32_t value;
            std::memcpy(&value, &bits, sizeof value);
            return value;
        }

        const char *missingText(BufferFamily family)
        {
            switch (family)
            {
            case BufferFamily::room:
                return "No rooms";
            case BufferFamily::item:
                return "No items";
            case BufferFamily::monster:
                return "No monsters";
            case BufferFamily::knownMonster:
                return "No known monsters";
            case BufferFamily::spell:
                return "No spells";
            case BufferFamily::profession:
                return "No classes";
            case BufferFamily::race:
                return "No races";
            case BufferFamily::shop:
                return "No shops";
            case BufferFamily::bankbook:
                return "No bankbooks";
            case BufferFamily::message:
                return "No messages";
            case BufferFamily::gang:
                return "No gangs";
            default:
                return "No buffer";
            }
        }

    } // namespace

    // 0043178f. WG alcblok consumes the low WORD of maximum-index + 1. Players
    // use the terminal count directly. Read each maximum at its allocation call;
    // the subsequent clear helpers retain counters/last-used slots unchanged.
    void allocate_buffers(BufferAllocationState &state, BufferLifecycleRuntime &runtime)
    {
        struct Allocation
        {
                BufferFamily family;
                std::size_t bytes;
        };

        const std::array<Allocation, 12> allocations{{
            {BufferFamily::room, 0x608},
            {BufferFamily::monster, 0x190},
            {BufferFamily::knownMonster, 0x2f4},
            {BufferFamily::item, 0x430},
            {BufferFamily::spell, 0x104},
            {BufferFamily::profession, 0x09c},
            {BufferFamily::race, 0x07e},
            {BufferFamily::shop, 0x1f8},
            {BufferFamily::bankbook, 0x04c},
            {BufferFamily::message, 0x100},
            {BufferFamily::gang, 0x100},
            {BufferFamily::player, 0x7ec},
        }};
        for (const auto &allocation : allocations)
        {
            const auto records = allocation.family == BufferFamily::player
                                     ? state.limits.terminals
                                     : static_cast<std::uint16_t>(
                                           static_cast<std::uint32_t>(maximum(allocation.family, state.limits)) + 1u);
            state.allocated[index(allocation.family)] =
                runtime.allocateBuffer(allocation.family, records, allocation.bytes);
        }

        constexpr std::array<BufferFamily, 12> clearOrder{{
            BufferFamily::player,
            BufferFamily::room,
            BufferFamily::monster,
            BufferFamily::knownMonster,
            BufferFamily::item,
            BufferFamily::spell,
            BufferFamily::profession,
            BufferFamily::race,
            BufferFamily::shop,
            BufferFamily::bankbook,
            BufferFamily::message,
            BufferFamily::gang,
        }};
        for (const auto family : clearOrder)
        {
            runtime.clearBuffer(family);
        }
    }

    // 00431907. One call writes one slot while a pass is pending. Crossing a
    // family's inclusive maximum advances to the next cache; item is last and
    // wraps to rooms while decrementing the pending-pass count.
    void save_next_buffer(IncrementalBufferSaveState &state, const BufferAllocationState &buffers,
                          BufferLifecycleRuntime &runtime)
    {
        if (state.pendingPasses <= 0 || state.family > 10)
        {
            return;
        }
        constexpr std::array<BufferFamily, 11> order{{
            BufferFamily::room,
            BufferFamily::monster,
            BufferFamily::knownMonster,
            BufferFamily::spell,
            BufferFamily::profession,
            BufferFamily::race,
            BufferFamily::shop,
            BufferFamily::bankbook,
            BufferFamily::message,
            BufferFamily::gang,
            BufferFamily::item,
        }};
        const auto selected = state.family;
        const auto family = order[selected];
        runtime.saveBuffer(family, static_cast<std::uint16_t>(state.slot));
        ++state.slot;
        if (signedBits(state.slot) <= maximum(family, buffers.limits))
        {
            return;
        }
        // Each native switch case stores its own next-family constant even if
        // the callback changed the shared family byte in the meantime.
        state.family = selected == 10 ? 0 : static_cast<std::uint8_t>(selected + 1);
        state.slot = 0;
        if (selected == 10)
        {
            state.pendingPasses = signedBits(static_cast<std::uint32_t>(state.pendingPasses) - 1u);
        }
    }

    // 00431b86. The write limit is applied independently to every family and
    // counts successful/dirty saves, not examined slots. Nonpositive input uses
    // the native practical-unlimited value 200000.
    void save_buffers(std::int32_t maximumWrites, const BufferAllocationState &buffers, BufferLifecycleRuntime &runtime)
    {
        constexpr std::array<BufferFamily, 11> order{{
            BufferFamily::room,
            BufferFamily::item,
            BufferFamily::monster,
            BufferFamily::knownMonster,
            BufferFamily::spell,
            BufferFamily::profession,
            BufferFamily::race,
            BufferFamily::shop,
            BufferFamily::bankbook,
            BufferFamily::message,
            BufferFamily::gang,
        }};
        const auto limit = maximumWrites < 1 ? 200000 : maximumWrites;
        for (const auto family : order)
        {
            if (!buffers.allocated[index(family)])
            {
                runtime.showStatus("Saving error", missingText(family));
                continue;
            }
            std::uint32_t writes = 0;
            for (std::uint32_t slot = 0;
                 signedBits(writes) < limit && signedBits(slot) <= maximum(family, buffers.limits); ++slot)
            {
                writes += runtime.saveBuffer(family, static_cast<std::uint16_t>(slot));
            }
            // TODO: native behavior: DWORD counters wrap; INT32_MAX bounds with
            // no effective write limit need not terminate. Do not saturate them.
        }
    }

    // 0042fad2. A negative rate is a status query. A nonnegative request starts a
    // cycle only while the native ready byte is set.
    void reinitialize_buffers(std::int32_t requestedRate, bool recover, BufferReinitializeState &state,
                              BufferReinitializeRuntime &runtime)
    {
        if (!state.readyToInitialize || requestedRate < 0)
        {
            if (requestedRate > 0)
            {
                runtime.append("You may not re-initialize during another initialization cycle.\r");
            }
            // The native report prints every counter with %d.
            const auto signedText = [](std::uint32_t value)
            { return std::to_string(static_cast<std::int32_t>(value)); };
            runtime.append("Last Cycle:  Map " + signedText(state.mapCursor) + ", Room " +
                           signedText(state.roomCursor) + ", Monster " + signedText(state.monsterCursor) + ", Known " +
                           signedText(state.knownCursor) + "/" + signedText(state.knownTotalAt128) + "\r");
            runtime.append("Active Monsters: " + signedText(state.activeMonsters) +
                           ", Known Monsters: " + signedText(state.knownMonsters) + "\r");
            const char *stage = "";
            switch (state.stage)
            {
            case 1:
                stage = "(Known Monsters)";
                break;
            case 2:
                stage = "(Rooms)";
                break;
            case 3:
                stage = "(Active Monsters)";
                break;
            case 4:
                stage = "(Finished)";
                break;
            default:
                break;
            }
            runtime.append("State: " + std::to_string(state.stage) + " " + stage + " ");
            if (state.recoveryMode)
            {
                runtime.append(" -- Recovery Mode");
            }
            // Two native prf calls: the rate, then the line end.
            runtime.append(" (Rate " + std::to_string(state.rate) + ")");
            runtime.append("\r");
            runtime.tell_user(runtime.currentUser());
            return;
        }

        state.readyToInitialize = false;
        state.generationRequested = true;
        state.recoveryRequested = recover;
        // A normal request does not clear an already-set recovery-mode byte.
        if (recover)
        {
            state.recoveryMode = true;
        }
        state.stage = 0;
        if (requestedRate != 0)
        {
            state.rate = requestedRate;
        }
        state.rate = std::clamp(state.rate, 10, 20000);
        state.mapCursor = 1;
        state.roomCursor = 1;
        state.monsterCursor = 1;
        state.knownCursor = 1;
        state.activeMonsters = 0;
        state.knownMonsters = 0;
        state.counter14 = 0;
        state.counter18 = 0;
        state.counter1c = 0;
        state.counter20 = 0;

        runtime.showStatus("MajorMUD Notice", "Reinitialize Requested");
        runtime.append("Reinitializing of MajorMUD started.\r");
        runtime.append("Rate: " + std::to_string(requestedRate) + "   Recover Mode: " + (recover ? "Yes\r" : "No\r"));
        runtime.tell_user(runtime.currentUser());
        runtime.schedulePreload(1);
    }

    // 0042fd12. This is a cooperative four-stage startup/recovery scan. The
    // cursor globals are checkpoints rather than ordinary loop variables: they
    // are changed only immediately before a scheduled continuation.
    void preload_and_generate_buffers(BufferPreloadState &state, BufferPreloadRuntime &runtime)
    {
        if (state.stage == 4)
        {
            return;
        }
        if (!state.hostCycleReady && state.rate < 200)
        {
            runtime.schedulePreload(4);
            return;
        }

        state.hostCycleReady = false;
        std::int32_t work = 0;
        runtime.serviceHost(0);

        if (state.recoveryRequested && state.stage == 0)
        {
            state.recoveryMode = true;
            runtime.showStatus("MajorMUD - Recovery Mode", "Detected Abnormal system shutdown");
        }
        runtime.resetCacheLoadCount();

        if (state.activeMonsters == 0)
        {
            state.activeMonsters = runtime.getLastActiveMonsterNumber();
            runtime.logMaximumActiveMonsters(state.activeMonsters);
            if (state.activeMonsters > 40000)
            {
                state.activeMonsters = 40000;
                runtime.showStatus("MajorMUD - Warning", "Please reset your WCCACMS2.DAT");
            }
        }
        if (state.activeMonsters != 0 && !state.activeNumberListBuilt)
        {
            if (runtime.buildActiveMonsterNumberList(state.activeMonsters) == 0)
            {
                state.activeNumberListBuilt = true;
            }
            else
            {
                runtime.showStatus("MajorMUD - Warning Unable to build the active list",
                                   "Please reset your WCCACMS2.DAT");
            }
        }
        if (state.knownMonsters == 0)
        {
            state.knownMonsters = runtime.getLastKnownMonsterNumber();
        }

        if (state.stage == 0)
        {
            if (!runtime.checkBeginUpdating("wccupda2.dat", false) && !runtime.checkBeginUpdating("wccupda2.dat", true))
            {
                runtime.resetUpdateProgress();
                runtime.showStatus("MajorMUD - Error", "No database update found - Game not started");
            }
            if (state.displayRoomCounts && !runtime.fileExists("DREAMUDS.WCC"))
            {
                state.displayRoomCounts = false;
            }
            state.stage = state.recoveryRequested ? 1 : 2;
        }

        if (runtime.corruptionPending())
        {
            if (!runtime.startupPollsUpdatesSynchronously())
            {
                runtime.pollUpdateByConfiguredMode();
            }
            else
            {
                runtime.showStatus("MajorMUD - Corruption Please wait",
                                   "Corrupt database detected - attempting to fix");
                while (runtime.corruptionPending())
                {
                    runtime.pollAutomaticUpdate();
                }
                runtime.saveAllBuffers();
            }
        }

        initialize_restocking_once(state.restockingInitialized, runtime);

        const auto fullBudgetExceeded = [&]
        { return state.rate != 20000 && (work >= state.rate || (runtime.cacheLoadCount() > 10 && state.rate < 200)); };
        const auto yieldFullBudget = [&]
        {
            runtime.schedulePreload(2);
            runtime.serviceHost(11);
        };

        if (state.stage == 1)
        {
            for (std::uint32_t knownNumber = state.knownCursor; knownNumber <= state.knownMonsters; ++knownNumber)
            {
                ++work;
                if (fullBudgetExceeded())
                {
                    state.knownCursor = knownNumber;
                    runtime.schedulePreload(2);
                    runtime.serviceHost(11);
                    return;
                }

                auto *known = const_cast<KnownMonsterRecord *>(runtime.get_known_monster_data(knownNumber));
                if (!known || known->gameLimitAtA6 == 0)
                {
                    continue;
                }

                for (std::uint32_t monsterNumber = state.knownTotalAt128; monsterNumber <= state.activeMonsters;
                     ++monsterNumber)
                {
                    ++work;
                    if (fullBudgetExceeded())
                    {
                        state.knownCursor = knownNumber;
                        state.knownTotalAt128 = monsterNumber;
                        yieldFullBudget();
                        return;
                    }
                    const auto *monster = runtime.get_monster_data(monsterNumber);
                    if (monster && monster->templateId == knownNumber)
                    {
                        ++state.activeCountForKnown;
                    }
                }
                if (known->activeAtA8 != state.activeCountForKnown)
                {
                    known->activeAtA8 = static_cast<std::uint16_t>(state.activeCountForKnown);
                    known->dirtyAt1BC = 1;
                }
                state.activeCountForKnown = 0;
                state.knownTotalAt128 = 1;
            }
            runtime.showStatus("MajorMUD - Recovery Mode", "Known Monsters checked");
            state.stage = 2;
            if (state.rate < 200)
            {
                runtime.schedulePreload(2);
                runtime.serviceHost(11);
                return;
            }
        }

        if (state.stage == 2)
        {
            if (state.mapCursor == 1)
            {
                state.counter20 = 0;
            }
            for (std::uint32_t map = state.mapCursor; state.counter20 < 100 && map < 0x80000000u; ++map)
            {
                if (state.roomCursor == 1)
                {
                    state.counter1c = 0;
                    state.sawRoomInCurrentMap = false;
                    state.countedCurrentMapMissing = false;
                    ++state.counter18;
                }
                else
                {
                    // TODO: fix (native behavior): local_d/local_e are undefined
                    // on a mid-map reentry. Retaining them in state models the
                    // apparent continuation intent without introducing C++ UB.
                }

                for (std::uint32_t roomNumber = state.roomCursor; state.counter1c < 50 && roomNumber < 0x80000000u;
                     ++roomNumber)
                {
                    ++work;
                    if (fullBudgetExceeded())
                    {
                        state.roomCursor = roomNumber;
                        state.mapCursor = map;
                        yieldFullBudget();
                        return;
                    }

                    auto *room = runtime.get_room_data(roomNumber, map);
                    if (!room)
                    {
                        ++state.counter1c;
                        if (!state.sawRoomInCurrentMap && !state.countedCurrentMapMissing)
                        {
                            ++state.counter20;
                            --state.counter18;
                            state.countedCurrentMapMissing = true;
                        }
                        continue;
                    }

                    state.sawRoomInCurrentMap = true;
                    ++state.counter14;
                    if (room->areaRecoveryStateAt5C0 < 0)
                    {
                        room->areaRecoveryStateAt5C0 = 0;
                        room->dirty = 1;
                    }

                    if (state.recoveryRequested)
                    {
                        for (auto &monsterId : room->monsterIds)
                        {
                            if (monsterId == 0)
                            {
                                continue;
                            }
                            const auto *monster = runtime.get_monster_data(monsterId);
                            if (!monster || monster->roomNumber != room->roomNumber ||
                                monster->mapNumber != room->mapNumber)
                            {
                                monsterId = 0;
                                room->dirty = 1;
                            }
                        }
                        if (room->regenerationCountAt606 != 0)
                        {
                            room->regenerationCountAt606 = 0;
                            room->dirty = 1;
                        }
                        if (room->areaRecoveryStateAt5C0 != 0)
                        {
                            room->areaRecoveryStateAt5C0 = 0;
                            room->dirty = 1;
                        }
                    }

                    if ((room->flagsAt564 & 8u) != 0 && room->entryMonsterAt5C8 == 0)
                    {
                        room->dirty = 1;
                        room->flagsAt564 &= ~8u;
                    }

                    if (room->entryMonsterAt5C8 != 0)
                    {
                        if ((room->flagsAt564 & 8u) != 0)
                        {
                            for (std::uint32_t monsterNumber = state.knownTotalAt128;
                                 (state.recoveryRequested || !state.entryMonsterFound) &&
                                 monsterNumber <= state.activeMonsters;
                                 ++monsterNumber)
                            {
                                ++work;
                                if (fullBudgetExceeded())
                                {
                                    state.roomCursor = roomNumber;
                                    state.mapCursor = map;
                                    state.knownTotalAt128 = monsterNumber;
                                    yieldFullBudget();
                                    return;
                                }
                                auto *monster = const_cast<MonsterRecord *>(runtime.get_monster_data(monsterNumber));
                                if (monster && monster->templateId == room->entryMonsterAt5C8 &&
                                    monster->mapNumber == room->mapNumber &&
                                    monster->generatedRoomAt120 == room->roomNumber)
                                {
                                    if (state.entryMonsterFound)
                                    {
                                        monster->currentHealthAt18 = -1;
                                        runtime.checkKillMonster(*monster, -1);
                                        // TODO: fix (native behavior): the DLL
                                        // keeps scanning even if this reload fails
                                        // and will dereference the null room.
                                        room = runtime.get_room_data(roomNumber, map);
                                    }
                                    state.entryMonsterFound = true;
                                }
                            }
                            state.knownTotalAt128 = 1;
                            if (state.recoveryRequested && state.rate < 200)
                            {
                                work = state.rate - 1;
                            }
                            if (!state.entryMonsterFound)
                            {
                                room->dirty = 1;
                                room->flagsAt564 &= ~8u;
                            }
                            state.entryMonsterFound = false;
                        }
                        if ((room->flagsAt564 & 8u) == 0)
                        {
                            const bool savedRecovery = state.recoveryMode;
                            state.recoveryMode = false;
                            runtime.generateMonster(room->roomNumber, room->mapNumber, 0, room->entryMonsterAt5C8, 0,
                                                    0x7fff, -1, 0, false);
                            state.recoveryMode = savedRecovery;
                        }
                    }

                    if (room->roomType == 3 || room->roomType == 1)
                    {
                        const bool savedRecovery = state.recoveryMode;
                        state.recoveryMode = false;
                        for (int generated = 0;; ++generated)
                        {
                            const auto number =
                                runtime.generateMonster(room->roomNumber, room->mapNumber, room->generatorOwnerAt560,
                                                        room->generatorMonsterAt468, room->generatorArgumentAt462,
                                                        room->levelOrGeneratorMaximumAt464, -1, 0, false);
                            // The native for-condition calls generate_monster before
                            // checking generated < 15, allowing a sixteenth call.
                            if (number == 0 || generated >= 15)
                            {
                                break;
                            }
                        }
                        state.recoveryMode = savedRecovery;
                    }

                    if (!state.generationRequested)
                    {
                        if (room->lastKilledMinutesAt562 != 0)
                        {
                            room->lastKilledMinutesAt562 = 0;
                            room->dirty = 1;
                        }
                        if (room->searchStateAt568 != 0 || room->searcherCount != 0)
                        {
                            room->searchStateAt568 = 0;
                            room->searcherCount = 0;
                            room->dirty = 1;
                        }

                        for (const auto itemNumber : room->placedItemIdsAt5CC)
                        {
                            if (itemNumber == 0)
                            {
                                continue;
                            }
                            bool alreadyPresent = false;
                            for (const auto visible : room->visibleItemIdsAt470)
                            {
                                if (visible == itemNumber)
                                {
                                    alreadyPresent = true;
                                }
                            }
                            if (!alreadyPresent)
                            {
                                for (const auto hidden : room->hiddenItemIdsAt4D8)
                                {
                                    if (hidden == itemNumber)
                                    {
                                        alreadyPresent = true;
                                    }
                                }
                            }
                            if (alreadyPresent)
                            {
                                continue;
                            }
                            const auto *item = runtime.get_item_data(itemNumber);
                            if (!item)
                            {
                                continue;
                            }
                            const bool hidden = !item_has_ability(0x8a, 0, item, runtime) && item->visibilityAt39E == 0;
                            runtime.addItemToRoom(room->roomNumber, room->mapNumber, itemNumber, hidden,
                                                  item->defaultUsesAt31E);
                        }

                        for (std::uint32_t exit = 0; exit < 10; ++exit)
                        {
                            if (room->exitRooms[exit] == 0)
                            {
                                continue;
                            }
                            auto &type = room->exitTypes[exit];
                            auto &parameter = room->exitParameters[exit];
                            auto &exitState = room->exitStates[exit];
                            switch (type)
                            {
                            case 2:
                                if (static_cast<std::int16_t>(exitState) != 2)
                                {
                                    exitState = 2;
                                    room->dirty = 1;
                                }
                                break;
                            case 6:
                                if ((parameter & 4u) == 0)
                                {
                                    if ((parameter & 8u) != 0)
                                    {
                                        const auto signedState = static_cast<std::int16_t>(exitState);
                                        if (signedState >= -10 && signedState <= 10 && signedState != 0)
                                        {
                                            const auto magnitude = std::abs(static_cast<int>(signedState));
                                            parameter = (1u << (magnitude + 4)) - 0x10u;
                                            room->dirty = 1;
                                        }
                                    }
                                }
                                else
                                {
                                    parameter = 2;
                                    room->dirty = 1;
                                }
                                break;
                            case 7:
                            case 11:
                                if (parameter != 2)
                                {
                                    parameter = 2;
                                    room->dirty = 1;
                                }
                                break;
                            case 9:
                            case 24:
                            {
                                const auto signedState = static_cast<std::int16_t>(exitState);
                                if (signedState == 1)
                                {
                                    exitState = 0;
                                    room->dirty = 1;
                                }
                                else if (signedState == 4)
                                {
                                    exitState = 3;
                                    room->dirty = 1;
                                }
                                break;
                            }
                            case 16:
                                runtime.addExitToList(room->roomNumber, room->mapNumber, exit,
                                                      static_cast<std::int16_t>(exitState));
                                break;
                            default:
                                break;
                            }
                        }
                    }
                }
                state.roomCursor = 1;
            }

            if (!state.displayRoomCounts)
            {
                if (state.recoveryRequested)
                {
                    runtime.showStatus("MajorMUD - Recovery Mode", "Rooms processed");
                }
            }
            else
            {
                runtime.showStatus("Room Counts", "Rooms: " + std::to_string(state.counter14) +
                                                      ", Maps: " + std::to_string(state.counter18));
            }
            work = state.rate / 2 - 2;
            state.stage = 3;
        }

        if (state.stage == 3)
        {
            for (std::uint32_t monsterNumber = state.monsterCursor; monsterNumber <= state.activeMonsters;
                 ++monsterNumber)
            {
                ++work;
                if (state.rate != 20000 &&
                    (state.rate / 2 < work || (runtime.cacheLoadCount() > 5 && state.rate < 200)))
                {
                    state.monsterCursor = monsterNumber;
                    runtime.serviceHost(11);
                    runtime.schedulePreload(2);
                    return;
                }

                auto *monster = const_cast<MonsterRecord *>(runtime.get_monster_data(monsterNumber));
                if (!monster)
                {
                    continue;
                }

                if (state.recoveryRequested)
                {
                    while (auto *room = runtime.get_room_data(monster->roomNumber, monster->mapNumber))
                    {
                        bool present = false;
                        int empty = -1;
                        for (int slot = 0; !present && slot < 15; ++slot)
                        {
                            if (room->monsterIds[slot] == monster->number)
                            {
                                present = true;
                            }
                            else if (room->monsterIds[slot] == 0 && empty == -1)
                            {
                                empty = slot;
                            }
                        }
                        if (!present && empty != -1)
                        {
                            room->dirty = 1;
                            room->monsterIds[empty] = monster->number;
                            present = true;
                        }
                        if (present)
                        {
                            // TODO: fix (native behavior): no null check precedes
                            // the entryMonsterAt5C8 dereference.
                            auto *generatedRoom =
                                runtime.get_room_data(monster->generatedRoomAt120, monster->mapNumber);
                            if (monster->templateId != generatedRoom->entryMonsterAt5C8)
                            {
                                generatedRoom->dirty = 1;
                                ++generatedRoom->regenerationCountAt606;
                                if (generatedRoom->areaRecoveryRoomAt5C4 != 0)
                                {
                                    if (auto *recoveryRoom = runtime.get_room_data(generatedRoom->areaRecoveryRoomAt5C4,
                                                                                   monster->mapNumber))
                                    {
                                        recoveryRoom->dirty = 1;
                                        recoveryRoom->areaRecoveryStateAt5C0 = static_cast<std::int16_t>(
                                            static_cast<std::uint16_t>(recoveryRoom->areaRecoveryStateAt5C0) + 1u);
                                    }
                                }
                            }
                            break;
                        }
                        if (monster->roomNumber == monster->generatedRoomAt120)
                        {
                            break;
                        }
                        monster->dirty = 1;
                        monster->roomNumber = monster->generatedRoomAt120;
                    }
                }

                if (monster->name[0] == '\0')
                {
                    std::strcpy(monster->name, "killme");
                    monster->dirty = 1;
                }
                if (static_cast<std::int16_t>(monster->lastAttackerUserAt12E) != -1)
                {
                    monster->lastAttackerUserAt12E = 0xffff;
                    monster->dirty = 1;
                }

                const auto *known = runtime.get_known_monster_data(monster->templateId);
                if (!known)
                {
                    continue;
                }
                const auto copyWord = [&](auto &destination, const auto source)
                {
                    if (destination != source)
                    {
                        destination = source;
                        monster->dirty = 1;
                    }
                };
                copyWord(monster->maximumHealthAt104, known->maximumHitPointsAt78);
                copyWord(monster->energyAt114, known->energyAt7A);
                copyWord(monster->stateAt106, static_cast<std::int16_t>(known->alignmentAtAE));
                copyWord(monster->followChanceAt108, known->followAt6E);
                copyWord(monster->regenerationAt130, known->hitPointRegenerationAt7C);
                copyWord(monster->experienceRewardAt110, known->experienceAt74);
                copyWord(monster->kindAt12C, static_cast<std::uint16_t>(known->groupAt54));
                copyWord(monster->templateWordAt134, known->activeWordAt1B0);
                copyWord(monster->templateWordAt136, known->activeWordAt1B2);
                copyWord(monster->templateByteAt138, known->activeByteAt1B4);
                copyWord(monster->templateDwordAt13C, known->activeDwordAt1B8);
                copyWord(monster->movementRoleAt148, static_cast<std::int16_t>(known->typeAtAA));
            }
        }

        state.readyToInitialize = true;
        state.stage = 4;
        if (state.recoveryMode)
        {
            runtime.broadcastGame("Recovery mode has now completed.\r");
        }
        state.recoveryMode = false;
        runtime.showStatus("MajorMUD Initialized", "Maps updated");
        runtime.scheduleBackgroundSave(runtime.backgroundSaveDelay());
        runtime.serviceHost(11);
    }

} // namespace wccmmud
