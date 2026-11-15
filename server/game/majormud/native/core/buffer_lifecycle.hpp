#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "command_methods.hpp"
#include "game_methods.hpp"
#include "restock_methods.hpp"

namespace wccmmud
{

    enum class BufferFamily : std::uint8_t
    {
        room,
        monster,
        knownMonster,
        item,
        spell,
        profession,
        race,
        shop,
        bankbook,
        message,
        gang,
        player,
        count
    };

    constexpr std::size_t bufferFamilyCount = static_cast<std::size_t>(BufferFamily::count);

    struct BufferLimits
    {
            // Native DWORD globals. The save/clear loops compare them as signed,
            // while alcblok and mem_get_* consume only WORD counts/indices.
            std::int32_t rooms = 0;
            std::int32_t monsters = 0;
            std::int32_t knownMonsters = 0;
            std::int32_t items = 0;
            std::int32_t spells = 0;
            std::int32_t classes = 0;
            std::int32_t races = 0;
            std::int32_t shops = 0;
            std::int32_t bankbooks = 0;
            std::int32_t messages = 0;
            std::int32_t gangs = 0;
            std::uint16_t terminals = 0;
    };

    struct BufferAllocationState
    {
            BufferLimits limits{};
            std::array<bool, bufferFamilyCount> allocated{};
    };

    struct IncrementalBufferSaveState
    {
            std::uint8_t family = 0;        // native byte_48213c
            std::uint32_t slot = 0;         // native dword_482140
            std::int32_t pendingPasses = 0; // native dword_482144
    };

    class BufferLifecycleRuntime
    {
        public:
            virtual ~BufferLifecycleRuntime() = default;
            // records is the USHORT quantity actually consumed by WG alcblok.
            virtual bool allocateBuffer(BufferFamily family, std::uint32_t records, std::size_t recordBytes) = 0;
            virtual void clearBuffer(BufferFamily family) = 0;
            // The DLL consumes only AL when accumulating successful writes.
            virtual std::uint8_t saveBuffer(BufferFamily family, std::uint16_t slot) = 0;
            virtual void showStatus(std::string_view title, std::string_view message) = 0;
    };

    void allocate_buffers(BufferAllocationState &state, BufferLifecycleRuntime &runtime);
    void save_next_buffer(IncrementalBufferSaveState &saveState, const BufferAllocationState &buffers,
                          BufferLifecycleRuntime &runtime);
    void save_buffers(std::int32_t maximumWrites, const BufferAllocationState &buffers,
                      BufferLifecycleRuntime &runtime);

    struct BufferReinitializeState
    {
            bool readyToInitialize = true;    // native byte_482010
            bool generationRequested = false; // native byte_48212c
            bool recoveryRequested = false;   // native byte_4790d5
            bool recoveryMode = false;        // native byte_482134
            std::uint8_t stage = 0;           // native byte_48212d
            std::int32_t rate = 10;           // native dword_482d7c
            std::uint32_t mapCursor = 1;
            std::uint32_t roomCursor = 1;
            std::uint32_t monsterCursor = 1;
            std::uint32_t knownCursor = 1;
            std::uint32_t activeMonsters = 0;
            std::uint32_t knownMonsters = 0;
            std::uint32_t counter14 = 0;
            std::uint32_t counter18 = 0;
            std::uint32_t counter1c = 0;
            std::uint32_t counter20 = 0;
            std::uint32_t knownTotalAt128 = 1; // native dword_482128 is initialized to 1
    };

    class BufferReinitializeRuntime : public BufferedGameOutput
    {
        public:
            virtual void showStatus(std::string_view title, std::string_view message) = 0;
            virtual void schedulePreload(int delay) = 0;
    };

    void reinitialize_buffers(std::int32_t requestedRate, bool recover, BufferReinitializeState &state,
                              BufferReinitializeRuntime &runtime);

    // Cooperative startup/recovery scan state shared with reinitialize_buffers.
    // Cursor values are written only when the native routine yields; completed
    // scans deliberately retain the last resume position for its status report.
    struct BufferPreloadState : BufferReinitializeState
    {
            bool hostCycleReady = false;           // native dword_479648 bit 0
            bool displayRoomCounts = false;        // native byte_4790d4
            bool activeNumberListBuilt = false;    // native dword_482130
            bool restockingInitialized = false;    // native dword_482138
            bool entryMonsterFound = false;        // native byte_48212e
            std::uint32_t activeCountForKnown = 0; // native dword_482124

            // The DLL leaves two stack bytes undefined when resuming in the middle of
            // a map. Retaining their prior values gives the intended continuation; the
            // implementation carries a TODO describing the native behavior.
            bool sawRoomInCurrentMap = false;
            bool countedCurrentMapMissing = false;
    };

    class BufferPreloadRuntime : public RoomRecords,
                                 public MonsterRecords,
                                 public ItemRecords,
                                 public RestockInitializationRuntime
    {
        public:
            virtual void resetCacheLoadCount() = 0;
            virtual std::int32_t cacheLoadCount() const = 0;
            virtual void serviceHost(std::int32_t mode) = 0; // FUN_0040af71
            virtual void schedulePreload(std::int32_t delay) = 0;

            virtual std::uint32_t getLastActiveMonsterNumber() = 0;
            virtual std::uint32_t getLastKnownMonsterNumber() = 0;
            virtual std::int32_t buildActiveMonsterNumberList(std::uint32_t maximumNumber) = 0;
            virtual void logMaximumActiveMonsters(std::uint32_t maximumNumber) = 0;

            // The second flag selects the native data-directory-prefixed fallback.
            virtual bool checkBeginUpdating(std::string_view file, bool fromDataDirectory) = 0;
            virtual void resetUpdateProgress() = 0;
            virtual bool fileExists(std::string_view path) = 0;
            virtual bool corruptionPending() const = 0;
            virtual bool startupPollsUpdatesSynchronously() const = 0;
            virtual void pollUpdateByConfiguredMode() = 0; // FUN_004029d7
            virtual void pollAutomaticUpdate() = 0;
            virtual void saveAllBuffers() = 0;

            virtual bool checkKillMonster(MonsterRecord &monster, int killerUser) = 0;
            virtual std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t group,
                                                  std::uint32_t monsterNumber, std::uint32_t minimumGeneration,
                                                  std::uint32_t maximumGeneration, int sourceUser,
                                                  std::uint8_t sourceFlag, bool bypassLimits) = 0;
            virtual void addItemToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden,
                                       std::int32_t uses) = 0;
            virtual void addExitToList(std::uint32_t room, std::uint32_t map, std::uint32_t exit,
                                       std::int32_t countdown) = 0;

            virtual void showStatus(std::string_view title, std::string_view message) = 0;
            virtual void broadcastGame(std::string_view message) = 0;
            virtual std::int32_t backgroundSaveDelay() const = 0;
            virtual void scheduleBackgroundSave(std::int32_t delay) = 0;
    };

    void preload_and_generate_buffers(BufferPreloadState &state, BufferPreloadRuntime &runtime);

} // namespace wccmmud
