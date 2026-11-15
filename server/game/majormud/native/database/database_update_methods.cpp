#include "database_update_methods.hpp"

#include <cstring>

namespace wccmmud
{
    namespace
    {

        void showProgress(DatabaseUpdateProgress &progress, BufferedGameOutput &output)
        {
            if (progress.silent)
            {
                return;
            }
            prf_wait_cycle(progress.waitCycle, output);
            output.tell_user(output.currentUser());
        }

        template <class Record>
        void insertFixed(const Record *record, RecordTable table, RecordDatabase &database,
                         DatabaseUpdateProgress &progress, BufferedGameOutput &output)
        {
            if (!record)
            {
                return;
            }
            database.dfaSetBlk(table);
            database.dfaInsertDup(record, sizeof *record); // return ignored by DLL
            database.dfaRstBlk();
            showProgress(progress, output);
        }

        bool differsAt(const void *first, const void *second, std::size_t offset, std::size_t bytes)
        {
            const auto *a = static_cast<const unsigned char *>(first) + offset;
            const auto *b = static_cast<const unsigned char *>(second) + offset;
            return std::memcmp(a, b, bytes) != 0;
        }

        void copyAt(void *destination, const void *source, std::size_t offset, std::size_t bytes)
        {
            auto *to = static_cast<unsigned char *>(destination) + offset;
            const auto *from = static_cast<const unsigned char *>(source) + offset;
            std::memcpy(to, from, bytes);
        }

        bool stringDiffersAt(const void *first, const void *second, std::size_t offset)
        {
            const auto *a = static_cast<const char *>(first) + offset;
            const auto *b = static_cast<const char *>(second) + offset;
            return std::strcmp(a, b) != 0;
        }

        void rebuildMonsterReferences(DatabaseUpdatePollingRuntime &runtime)
        {
            runtime.loadMonsterQuickReferences();
            runtime.scheduleMonsterQuickReferenceReload(0x3c);
        }

        std::int32_t signedUpdateDword(std::uint32_t bits)
        {
            std::int32_t value;
            std::memcpy(&value, &bits, sizeof value);
            return value;
        }

        void saveKnownMonsterBuffers(DatabaseUpdatePollingState &state, DatabaseUpdatePollingRuntime &runtime)
        {
            if ((state.saveModeAt4790EA != 0 || state.modeAt4906C1 == 5) && state.knownMonsterCacheAt48205C != nullptr)
            {
                // INC EBX wraps; JLE reloads the signed bound after every callback.
                // A stable INT_MAX bound never ends, including across DWORD wrap.
                for (std::uint32_t slot = 0; signedUpdateDword(slot) <= state.maximumKnownMonsterBufferAt482C64; ++slot)
                {
                    runtime.saveKnownMonsterBuffer(slot);
                }
            }
        }

    } // namespace

    // 0045e790. Preserve the original separate host operations and late reads.
    // The filename is one retained pointer; callbacks may change its bytes.
    bool begin_updating(const char *path, DatabaseUpdatePollingState &state, DatabaseUpdateOpeningRuntime &runtime)
    {
        if (state.automatic != 0)
        {
            runtime.append("Automatic updating in progress.  Please wait.\r");
            runtime.tell_user(runtime.currentUser());
            return false;
        }
        if (runtime.accessUpdateFile(path) != 0)
        {
            return false;
        }
        std::uint16_t time, date;
        runtime.getUpdateFileTime(path, &time, &date);
        runtime.countUpdateFile(path);
        const char *sizeText = runtime.formatUpdateFileSize(runtime.updateFileByteCount());
        const char *timeText = runtime.formatUpdateFileTime(time);
        const char *dateText = runtime.formatUpdateFileDate(date);
        runtime.printUpdateFileInfo(path, dateText, timeText, sizeText);
        runtime.tell_user(runtime.currentUser());
        state.databaseAt48BE10 = runtime.openUpdateDatabase(path, 0x7f0, nullptr);
        runtime.selectUpdateDatabase(state.databaseAt48BE10);
        if (!runtime.acquireLastUpdateRecord())
        {
            runtime.resetSelection();
            runtime.closeUpdateDatabase(state.databaseAt48BE10);
            state.databaseAt48BE10 = nullptr;
            return false;
        }
        runtime.resetSelection();
        state.currentKey = 0;
        runtime.beginUpdatePolling(runtime.currentUser());
        return true;
    }

    // 0045e8b4. There is no automatic-busy guard and no NULL-open early return.
    // A preexisting handle is overwritten, not closed. Empty validation leaves
    // the opened handle selected even after close; that host quirk stays visible.
    bool check_begin_updating(const char *path, DatabaseUpdatePollingState &state,
                              DatabaseUpdateOpeningRuntime &runtime)
    {
        if (runtime.accessUpdateFile(path) != 0)
        {
            return false;
        }
        std::uint16_t time, date;
        runtime.getUpdateFileTime(path, &time, &date);
        runtime.countUpdateFile(path);
        const char *sizeText = runtime.formatUpdateFileSize(runtime.updateFileByteCount());
        const char *timeText = runtime.formatUpdateFileTime(time);
        const char *dateText = runtime.formatUpdateFileDate(date);
        char notice[68];
        runtime.formatUpdateFoundNotice(notice, dateText, timeText, sizeText);
        runtime.showUpdateStatus("MajorMUD Found Database Update", notice);
        state.databaseAt48BE10 = runtime.openUpdateDatabase(path, 0x7f0, nullptr);
        runtime.selectUpdateDatabase(state.databaseAt48BE10);
        if (!runtime.acquireLastUpdateRecord())
        {
            runtime.resetSelection();
            runtime.closeUpdateDatabase(state.databaseAt48BE10);
            state.databaseAt48BE10 = nullptr;
            return false;
        }
        runtime.resetSelection();
        state.currentKey = 0;
        state.automatic = 1;
        return true;
    }

    // 0045e4e4. Manual imports process one record per poll. Completion rebuilds
    // monster references and restores the sysop prompt. Only the already-closed
    // path prints Done Updating and starts limited-item refresh.
    void update_polling_routine(DatabaseUpdatePollingState &state, DatabaseUpdatePollingRuntime &runtime)
    {
        runtime.diagnosticPhase(0x12);
        if (!state.databaseAt48BE10)
        {
            rebuildMonsterReferences(runtime);
            runtime.append("\bDone Updating\r");
            runtime.stopPolling(runtime.currentUser());
            state.currentKey = 0;
            runtime.databaseUpdateProbe();
            runtime.beginLimitedItemRefresh(0);
            runtime.diagnosticPhase(0x0b);
            return;
        }

        runtime.selectUpdateDatabase(state.databaseAt48BE10);
        if (runtime.acquireNextUpdateRecord(&state.currentKey))
        {
            const auto *record = runtime.currentUpdateRecordBuffer(state.databaseAt48BE10);
            std::uint32_t recordKey;
            std::memcpy(&recordKey, record, sizeof recordKey);
            state.currentKey = recordKey;
            runtime.applyUpdateRecord(record);
            runtime.resetSelection();
            runtime.diagnosticPhase(0x0b);
            return;
        }

        runtime.resetSelection();
        runtime.closeUpdateDatabase(state.databaseAt48BE10);
        state.databaseAt48BE10 = nullptr;
        rebuildMonsterReferences(runtime);
        runtime.append("\bDone\r");
        runtime.stopPolling(runtime.currentUser());
        runtime.append("\r\x1b[1;30m[\x1b[0mMAJORMUD Sysop\x1b[1;30m]"
                       "\x1b[0m: ");
        runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
        runtime.tell_user(runtime.currentUser());
        runtime.setCurrentUserSubstate(0x0b);
        state.currentKey = 0;
        runtime.databaseUpdateProbe();
        runtime.diagnosticPhase(0x0b);
    }

    // 0045e641. Automatic completion also flushes every known-monster cache slot
    // when the native mode/configuration requires it and displays a host notice
    // only when this call observes end-of-file on an open update database.
    void automatic_update_polling_routine(DatabaseUpdatePollingState &state, DatabaseUpdatePollingRuntime &runtime)
    {
        runtime.diagnosticPhase(0x11);
        if (state.databaseAt48BE10)
        {
            runtime.selectUpdateDatabase(state.databaseAt48BE10);
            if (runtime.acquireNextUpdateRecord(&state.currentKey))
            {
                const auto *record = runtime.currentUpdateRecordBuffer(state.databaseAt48BE10);
                std::uint32_t recordKey;
                std::memcpy(&recordKey, record, sizeof recordKey);
                state.currentKey = recordKey;
                runtime.applyUpdateRecord(record);
                runtime.resetSelection();
                runtime.diagnosticPhase(0x0b);
                return;
            }
            runtime.resetSelection();
            runtime.closeUpdateDatabase(state.databaseAt48BE10);
            state.databaseAt48BE10 = nullptr;
            saveKnownMonsterBuffers(state, runtime);
            rebuildMonsterReferences(runtime);
            runtime.showStatus("MajorMUD Notice", "Automatic Database Update Complete");
        }
        else
        {
            saveKnownMonsterBuffers(state, runtime);
            rebuildMonsterReferences(runtime);
        }
        state.automatic = 0;
        state.currentKey = 0;
        runtime.databaseUpdateProbe();
        runtime.diagnosticPhase(0x0b);
    }

    // 004029d7. Comparisons use the counter value from before the increment.
    // Mode five intentionally polls synchronously until the callback clears the
    // shared active byte.
    void poll_automatic_update_by_mode(AutomaticUpdateThrottle &state, std::int32_t suppliedPeriod,
                                       AutomaticUpdatePoller &poller)
    {
        if (!state.updateActive)
        {
            return;
        }
        const auto previous = state.counter;
        switch (state.mode)
        {
        case 1:
            state.counter = static_cast<std::int32_t>(static_cast<std::uint32_t>(state.counter) + 1u);
            if (state.baseTicks <= previous)
            {
                state.counter = 0;
                poller.pollAutomaticUpdate();
            }
            return;
        case 2:
        case 3:
        {
            state.counter = static_cast<std::int32_t>(static_cast<std::uint32_t>(state.counter) + 1u);
            const auto threshold = static_cast<std::int32_t>((static_cast<std::uint32_t>(state.baseTicks) + 1u) *
                                                             static_cast<std::uint32_t>(state.mode) * 10u);
            if (threshold <= previous)
            {
                state.counter = 0;
                poller.pollAutomaticUpdate();
            }
            return;
        }
        case 4:
            state.counter = static_cast<std::int32_t>(static_cast<std::uint32_t>(state.counter) + 1u);
            if (suppliedPeriod / 2 <= previous)
            {
                state.counter = 0;
                poller.pollAutomaticUpdate();
            }
            return;
        case 5:
            while (state.updateActive)
            {
                poller.pollAutomaticUpdate();
            }
            return;
        default:
            poller.pollAutomaticUpdate();
            return;
        }
    }

    // 0045ba58. Only the fields tested by the native importer trigger replacement;
    // the dirty byte and opaque tail do not participate in the comparison.
    void update_race_record_for_import(const RaceRecord *incoming, RaceRecord *existing,
                                       DatabaseUpdateProgress &progress, BufferedGameOutput &output)
    {
        if (!incoming || !existing)
        {
            return;
        }
        bool changed = stringDiffersAt(incoming, existing, 0x02) || stringDiffersAt(incoming, existing, 0x5c);
        constexpr std::size_t words[] = {0x20, 0x22, 0x24, 0x26, 0x28, 0x2a, 0x2c, 0x2e, 0x30,
                                         0x46, 0x62, 0x66, 0x68, 0x6a, 0x6c, 0x6e, 0x70};
        for (const auto offset : words)
        {
            changed = changed || differsAt(incoming, existing, offset, 2);
        }
        for (std::size_t slot = 0; slot < 10; ++slot)
        {
            changed = changed || differsAt(incoming, existing, 0x32 + slot * 2, 2);
            changed = changed || differsAt(incoming, existing, 0x48 + slot * 2, 2);
        }
        if (changed)
        {
            std::memcpy(existing, incoming, sizeof *existing);
            existing->dirtyAt64 = 1;
        }
        showProgress(progress, output);
    }

    // 0045bbc3.
    void update_class_record_for_import(const ClassRecord *incoming, ClassRecord *existing,
                                        DatabaseUpdateProgress &progress, BufferedGameOutput &output)
    {
        if (!incoming || !existing)
        {
            return;
        }
        bool changed = stringDiffersAt(incoming, existing, 0x02) || stringDiffersAt(incoming, existing, 0x5e) ||
                       differsAt(incoming, existing, 0x64, 4);
        constexpr std::size_t words[] = {0x20, 0x22, 0x24, 0x26, 0x28, 0x2a, 0x40, 0x42, 0x44, 0x46, 0x48};
        for (const auto offset : words)
        {
            changed = changed || differsAt(incoming, existing, offset, 2);
        }
        for (std::size_t slot = 0; slot < 10; ++slot)
        {
            changed = changed || differsAt(incoming, existing, 0x2c + slot * 2, 2);
            changed = changed || differsAt(incoming, existing, 0x4a + slot * 2, 2);
        }
        if (changed)
        {
            std::memcpy(existing, incoming, sizeof *existing);
            existing->dirtyAt68 = 1;
        }
        showProgress(progress, output);
    }

    // 0045bcea. Room imports merge design fields with live state. Exit parameters
    // and states follow the exit-type policy; hidden items are added individually
    // after obsolete entries are reclaimed, rather than replacing the whole list.
    void update_room_record_for_import(const RoomRecord *incoming, RoomRecord *existing, ItemRecords &items,
                                       DatabaseUpdateProgress &progress, BufferedGameOutput &output)
    {
        if (!incoming || !existing)
        {
            return;
        }

        bool changed = false;
        for (std::size_t slot = 0; slot < 10 && !changed; ++slot)
        {
            changed = incoming->exitRooms[slot] != existing->exitRooms[slot] ||
                      incoming->exitTypes[slot] != existing->exitTypes[slot];
            if (changed)
            {
                break;
            }
            const auto parameterChanged = incoming->exitParameters[slot] != existing->exitParameters[slot];
            const auto stateChanged = incoming->exitStates[slot] != existing->exitStates[slot];
            const auto visibilityChanged = incoming->exitVisibilityAt3B0[slot] != existing->exitVisibilityAt3B0[slot];
            const auto messageChanged = incoming->exitMessages[slot] != existing->exitMessages[slot];
            switch (incoming->exitTypes[slot])
            {
            case 1:
            case 2:
            case 9:
            case 18:
            case 24:
                changed = parameterChanged || visibilityChanged || messageChanged;
                break;
            case 6:
            case 7:
            case 11:
                changed = stateChanged || visibilityChanged || messageChanged;
                break;
            case 16:
                changed = parameterChanged || stateChanged || messageChanged;
                break;
            default:
                changed = parameterChanged || stateChanged || visibilityChanged || messageChanged;
                break;
            }
        }
        for (std::size_t slot = 0; slot < 10 && !changed; ++slot)
        {
            changed = incoming->placedItemIdsAt5CC[slot] != existing->placedItemIdsAt5CC[slot];
        }
        // Native import marks every room with an incoming hidden item as changed,
        // even if that item is already present in the destination.
        for (std::size_t slot = 0; slot < 15 && !changed; ++slot)
        {
            changed = incoming->hiddenItemIdsAt4D8[slot] != 0;
        }

        // Only flags 0, 1, and 2 synchronize in both directions. Flag 6 may be
        // cleared by the import but cannot be newly set by it.
        const auto mergedFlags = (existing->flagsAt564 & ~0x47u) | (incoming->flagsAt564 & 0x07u) |
                                 (existing->flagsAt564 & incoming->flagsAt564 & 0x40u);
        changed |= mergedFlags != existing->flagsAt564;
        existing->flagsAt564 = mergedFlags;

        constexpr std::size_t strings[] = {
            0x105, 0x13a, 0x181, 0x1c8, 0x20f, 0x256, 0x29d, 0x2e4, 0x32b,
        };
        for (const auto offset : strings)
        {
            if (changed)
            {
                break;
            }
            changed = stringDiffersAt(incoming, existing, offset);
        }

        struct FieldSpan
        {
                std::size_t offset;
                std::size_t bytes;
        };

        constexpr FieldSpan fields[] = {
            {0x43c, 2}, {0x440, 4}, {0x462, 2}, {0x464, 2}, {0x468, 4}, {0x46c, 2}, {0x46e, 2},
            {0x55c, 1}, {0x55e, 2}, {0x560, 2}, {0x56c, 4}, {0x570, 4}, {0x5b4, 4}, {0x5b8, 4},
            {0x5bc, 2}, {0x5be, 2}, {0x5c4, 4}, {0x5c8, 4}, {0x5f4, 4}, {0x5fa, 2}, {0x600, 4},
        };
        for (const auto &field : fields)
        {
            if (changed)
            {
                break;
            }
            changed = differsAt(incoming, existing, field.offset, field.bytes);
        }

        if (changed)
        {
            for (std::size_t slot = 0; slot < 10; ++slot)
            {
                existing->exitRooms[slot] = incoming->exitRooms[slot];
                const bool typeChanged = existing->exitTypes[slot] != incoming->exitTypes[slot];
                existing->exitTypes[slot] = incoming->exitTypes[slot];
                if (typeChanged)
                {
                    existing->exitParameters[slot] = incoming->exitParameters[slot];
                    existing->exitStates[slot] = incoming->exitStates[slot];
                }
                else
                {
                    switch (incoming->exitTypes[slot])
                    {
                    case 2:
                        existing->exitParameters[slot] = incoming->exitParameters[slot];
                        existing->exitStates[slot] = 2;
                        break;
                    case 7:
                    case 11:
                        existing->exitParameters[slot] = 2;
                        existing->exitStates[slot] = incoming->exitStates[slot];
                        break;
                    case 1:
                    case 18:
                        existing->exitParameters[slot] = incoming->exitParameters[slot];
                        break; // preserve the live exit state
                    default:
                        existing->exitParameters[slot] = incoming->exitParameters[slot];
                        existing->exitStates[slot] = incoming->exitStates[slot];
                        break;
                    }
                }
                existing->exitVisibilityAt3B0[slot] = incoming->exitVisibilityAt3B0[slot];
                existing->exitMessages[slot] = incoming->exitMessages[slot];
                existing->placedItemIdsAt5CC[slot] = incoming->placedItemIdsAt5CC[slot];
            }

            for (std::size_t incomingSlot = 0; incomingSlot < 15; ++incomingSlot)
            {
                const auto itemNumber = incoming->hiddenItemIdsAt4D8[incomingSlot];
                const auto *item = itemNumber ? items.get_item_data(itemNumber) : nullptr;
                if (!item || item->visibilityAt39E != 0)
                {
                    continue;
                }
                bool found = false;
                for (std::size_t slot = 0; slot < 15 && !found; ++slot)
                {
                    const auto currentNumber = existing->hiddenItemIdsAt4D8[slot];
                    if (currentNumber == 0)
                    {
                        continue;
                    }
                    if (currentNumber == itemNumber)
                    {
                        found = true;
                        break;
                    }
                    const auto *current = items.get_item_data(currentNumber);
                    if (!current || (current->visibilityAt39E != 0 && current->gameLimit == 0))
                    {
                        existing->hiddenItemIdsAt4D8[slot] = 0;
                        existing->hiddenItemUsesAt514[slot] = -1;
                    }
                }
                if (!found)
                {
                    for (std::size_t slot = 0; slot < 15; ++slot)
                    {
                        if (existing->hiddenItemIdsAt4D8[slot] != 0)
                        {
                            continue;
                        }
                        existing->hiddenItemIdsAt4D8[slot] = itemNumber;
                        existing->hiddenItemUsesAt514[slot] = incoming->hiddenItemUsesAt514[incomingSlot];
                        break;
                    }
                }
            }
            for (const auto offset : strings)
            {
                auto *destination = reinterpret_cast<char *>(existing) + offset;
                const auto *source = reinterpret_cast<const char *>(incoming) + offset;
                std::strcpy(destination, source);
            }
            for (const auto &field : fields)
            {
                copyAt(existing, incoming, field.offset, field.bytes);
            }
            existing->dirty = 1;
        }
        showProgress(progress, output);
    }

    // 0045cb82. Item imports compare and copy only the design fields. In
    // particular, the item number, live owner count at +0x2f0, dirty byte, and
    // unidentified gaps remain on the cached record. String copies stop at NUL,
    // preserving any bytes after it just as the DLL's strcpy calls do.
    void update_item_record_for_import(const ItemRecord *incoming, ItemRecord *existing,
                                       DatabaseUpdateProgress &progress, BufferedGameOutput &output)
    {
        if (!incoming || !existing)
        {
            return;
        }

        struct FieldSpan
        {
                std::size_t offset;
                std::size_t bytes;
        };

        constexpr FieldSpan fields[] = {
            {0x004, 2},      {0x006, 2}, {0x2f2, 2}, {0x2f4, 2},      {0x2f6, 20 * 2}, // ability IDs
            {0x31e, 2},      {0x320, 2}, {0x322, 2}, {0x324, 10 * 2},                  // class restrictions
            {0x338, 2},      {0x33a, 2}, {0x33c, 2}, {0x33e, 2},      {0x340, 2},      {0x342, 2}, {0x344, 10 * 4},
            {0x36c, 10 * 4}, {0x394, 2}, {0x396, 2}, {0x398, 1},      {0x39a, 2},      {0x39c, 2}, {0x39e, 2},
            {0x3a0, 2},      {0x3a4, 4}, {0x3a8, 4}, {0x3ac, 2},      {0x3b0, 4},      {0x3b4, 4}, {0x3b8, 4},
            {0x3bc, 4},      {0x3c0, 4}, {0x3dc, 2}, {0x3de, 2},      {0x3e2, 20 * 2}, // ability values
            {0x40c, 4},      {0x410, 4}, {0x414, 4}, {0x418, 4},      {0x41c, 4},      {0x420, 4}, {0x424, 4},
            {0x428, 1},      {0x429, 1}, {0x42a, 1}, {0x42b, 1},      {0x42c, 1},
        };
        constexpr std::size_t strings[] = {
            0x0ad, 0x0cb, 0x108, 0x145, 0x182, 0x1bf, 0x1fc, 0x239, 0x276, 0x2b3,
        };

        bool changed = false;
        for (const auto &field : fields)
        {
            changed |= differsAt(incoming, existing, field.offset, field.bytes);
        }
        for (const auto offset : strings)
        {
            changed |= stringDiffersAt(incoming, existing, offset);
        }

        if (changed)
        {
            for (const auto &field : fields)
            {
                auto *destination = reinterpret_cast<char *>(existing) + field.offset;
                const auto *source = reinterpret_cast<const char *>(incoming) + field.offset;
                std::memcpy(destination, source, field.bytes);
            }
            for (const auto offset : strings)
            {
                auto *destination = reinterpret_cast<char *>(existing) + offset;
                const auto *source = reinterpret_cast<const char *>(incoming) + offset;
                std::strcpy(destination, source);
            }
            existing->dirtyAt3E0 = 1;
        }
        showProgress(progress, output);
    }

    // 0045d47b. Import template/gameplay fields but retain live monster state:
    // the record number, active count, kill timestamps, and dirty byte are not
    // among the selected fields. The four 0x47-byte descriptions are C strings.
    void update_known_monster_for_import(const KnownMonsterRecord *incoming, KnownMonsterRecord *existing,
                                         DatabaseUpdateProgress &progress, BufferedGameOutput &output)
    {
        if (!incoming || !existing)
        {
            return;
        }

        struct FieldSpan
        {
                std::size_t offset;
                std::size_t bytes;
        };

        constexpr FieldSpan fields[] = {
            {0x054, 2},     {0x058, 4},     {0x05c, 2},     {0x060, 4},      {0x064, 4},      {0x068, 2},
            {0x06a, 2},     {0x06c, 2},     {0x06e, 2},     {0x070, 2},      {0x072, 1},      {0x074, 4},
            {0x078, 2},     {0x07a, 2},     {0x07c, 2},     {0x07e, 10 * 2}, {0x092, 10 * 2}, // abilities
            {0x0a6, 2},     {0x0aa, 2},     {0x0ac, 1},     {0x0ad, 1},      {0x0ae, 2},      {0x0b0, 2},
            {0x0b2, 1},     {0x0b8, 4},     {0x0bc, 4},     {0x0c0, 10 * 4}, {0x0e8, 10 * 2}, {0x0fc, 10},
            {0x108, 4},     {0x10c, 4},     {0x110, 4},     {0x114, 4},      {0x118, 4},      {0x11c, 4},
            {0x120, 2},     {0x124, 4},     {0x128, 5},     {0x12e, 5 * 2},  {0x138, 5},      {0x13e, 5 * 2},
            {0x148, 5 * 2}, {0x154, 5 * 4}, {0x168, 5 * 4}, {0x17c, 5 * 4},  {0x190, 5 * 2},  {0x19c, 4},
            {0x1a0, 2},     {0x1a2, 1},     {0x1a4, 5 * 2}, {0x1ae, 2},      {0x1b0, 2},      {0x1b2, 2},
            {0x1b4, 1},     {0x1b8, 4},     {0x1be, 2},     {0x1c0, 5 * 2},  {0x1ca, 5},      {0x1cf, 5},
            {0x2f0, 1},
        };
        constexpr std::size_t strings[] = {
            0x036, 0x1d4, 0x21b, 0x262, 0x2a9,
        };

        bool changed = false;
        for (const auto &field : fields)
        {
            changed |= differsAt(incoming, existing, field.offset, field.bytes);
        }
        for (const auto offset : strings)
        {
            changed |= stringDiffersAt(incoming, existing, offset);
        }

        if (changed)
        {
            for (const auto &field : fields)
            {
                auto *destination = reinterpret_cast<char *>(existing) + field.offset;
                const auto *source = reinterpret_cast<const char *>(incoming) + field.offset;
                std::memcpy(destination, source, field.bytes);
            }
            for (const auto offset : strings)
            {
                auto *destination = reinterpret_cast<char *>(existing) + offset;
                const auto *source = reinterpret_cast<const char *>(incoming) + offset;
                std::strcpy(destination, source);
            }
            existing->dirtyAt1BC = 1;
        }
        showProgress(progress, output);
    }

    // 0045d402. This comparison includes every byte, including incoming dirty
    // state; a difference copies the complete logical record then sets dirty.
    void update_spell_record_for_import(const SpellRecord *incoming, SpellRecord *existing,
                                        DatabaseUpdateProgress &progress, BufferedGameOutput &output)
    {
        if (!incoming || !existing)
        {
            return;
        }
        if (std::memcmp(incoming, existing, sizeof *incoming) != 0)
        {
            std::memcpy(existing, incoming, sizeof *incoming);
            existing->dirtyAt100 = 1;
        }
        showProgress(progress, output);
    }

    // 0045dccf. Only the three WCCMSG2 strings are imported; opaque words and the
    // remaining trailing data stay with the existing record.
    void update_message_record_for_import(const MessageRecord *incoming, MessageRecord *existing,
                                          DatabaseUpdateProgress &progress, BufferedGameOutput &output)
    {
        if (!incoming || !existing)
        {
            return;
        }
        const bool changed = std::strcmp(incoming->line1, existing->line1) != 0 ||
                             std::strcmp(incoming->line2, existing->line2) != 0 ||
                             std::strcmp(incoming->line3, existing->line3) != 0;
        if (changed)
        {
            std::strcpy(existing->line1, incoming->line1);
            std::strcpy(existing->line2, incoming->line2);
            std::strcpy(existing->line3, incoming->line3);
            existing->trailing[8] = 1; // byte +0xfa
        }
        showProgress(progress, output);
    }

    // 0045dda7. Imported actions marked with destination flag 0x40 are retained.
    void update_action_record_for_import(const ActionRecord *incoming, const ActionRecord *existing,
                                         RecordDatabase &database, DatabaseUpdateProgress &progress,
                                         BufferedGameOutput &output)
    {
        if (!incoming || !existing || (existing->flagsAt38E & 0x40u) != 0)
        {
            return;
        }
        database.dfaSetBlk(RecordTable::action);
        database.dfaUpdateDup(incoming, sizeof *incoming); // return ignored by DLL
        database.dfaRstBlk();
        showProgress(progress, output);
    }

    // 0045ddf8. Equal fixed records still advance the visible progress spinner.
    void update_text_block_for_import(const TextBlockRecord *incoming, const TextBlockRecord *existing,
                                      RecordDatabase &database, DatabaseUpdateProgress &progress,
                                      BufferedGameOutput &output)
    {
        if (!incoming || !existing)
        {
            return;
        }
        if (std::memcmp(incoming, existing, sizeof *incoming) == 0)
        {
            showProgress(progress, output);
            return;
        }

        database.dfaSetBlk(RecordTable::textBlock);
        const bool updated = database.dfaUpdateDup(incoming, sizeof *incoming);
        if (updated)
        {
            showProgress(progress, output);
        }
        database.dfaRstBlk();
    }

    // 0045de77.
    void insert_race_for_import(const RaceRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                BufferedGameOutput &output)
    {
        insertFixed(record, RecordTable::race, database, progress, output);
    }

    // 0045deb8.
    void insert_class_for_import(const ClassRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                 BufferedGameOutput &output)
    {
        insertFixed(record, RecordTable::profession, database, progress, output);
    }

    // 0045def9.
    void insert_room_for_import(const RoomRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                BufferedGameOutput &output)
    {
        insertFixed(record, RecordTable::room, database, progress, output);
    }

    // 0045df3a.
    void insert_shop_for_import(const ShopRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                BufferedGameOutput &output)
    {
        insertFixed(record, RecordTable::shop, database, progress, output);
    }

    // 0045df7b.
    void insert_item_for_import(const ItemRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                BufferedGameOutput &output)
    {
        insertFixed(record, RecordTable::item, database, progress, output);
    }

    // 0045dfbc.
    void insert_spell_for_import(const SpellRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                 BufferedGameOutput &output)
    {
        insertFixed(record, RecordTable::spell, database, progress, output);
    }

    // 0045dffd.
    void insert_known_monster_for_import(const KnownMonsterRecord *record, RecordDatabase &database,
                                         DatabaseUpdateProgress &progress, BufferedGameOutput &output)
    {
        insertFixed(record, RecordTable::knownMonster, database, progress, output);
    }

    // 0045e03e.
    void insert_message_for_import(const MessageRecord *record, RecordDatabase &database,
                                   DatabaseUpdateProgress &progress, BufferedGameOutput &output)
    {
        insertFixed(record, RecordTable::message, database, progress, output);
    }

    // 0045e07f. dfaInsertV receives strlen's EAX after ADD AX,0x17. The low
    // word wraps without carrying into the original high word.
    void insert_text_block_for_import(const TextBlockRecord *record, RecordDatabase &database,
                                      DatabaseUpdateProgress &progress, BufferedGameOutput &output)
    {
        if (!record)
        {
            return;
        }
        database.dfaSetBlk(RecordTable::textBlock);
        const auto length = static_cast<std::uint32_t>(std::strlen(record->encodedText));
        const auto bytes = (length & 0xffff0000u) | static_cast<std::uint16_t>(length + 0x17u);
        database.dfaInsertVariable(record, bytes); // return ignored by DLL
        database.dfaRstBlk();
        showProgress(progress, output);
    }

    // 0045e0d2.
    void insert_action_for_import(const ActionRecord *record, RecordDatabase &database,
                                  DatabaseUpdateProgress &progress, BufferedGameOutput &output)
    {
        insertFixed(record, RecordTable::action, database, progress, output);
    }

} // namespace wccmmud
