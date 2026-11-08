#pragma once

#include "buffer_lifecycle.hpp"
#include "item_inventory_methods.hpp"
#include "item_trail_methods.hpp"
#include "logging_methods.hpp"

#include <cstdint>

namespace wccmmud
{

struct CleanupSettings
{
        std::uint32_t normalStartRoom = 0x88d; // DAT_00482cfc after init
        std::uint32_t evilStartRoom = 0x8e;    // DAT_00482d00 after init
        std::int32_t forgivenessCap = 12;      // DAT_00482dd8, option 44
        std::int32_t ticksPerForgiveness = 60; // DAT_00482dd0, option 45
        std::int32_t forgivenessPerPeriod = 1; // DAT_00482dd4, option 46
};

struct CleanupServices
{
        BufferAllocationState &buffers;
        NativeLogState &log;
};

class GameCleanupRuntime : public PlayerRecords,
                           public ItemRecords,
                           public RoomRecords,
                           public ShopRecords,
                           public RecordDatabase,
                           public RoomItemRuntime,
                           public BufferLifecycleRuntime,
                           public NativeLogRuntime
{
    public:
        virtual void serviceHost(std::int32_t mode) = 0;    // FUN_0040af71
        virtual bool cleanupDiagnosticsEnabled() const = 0; // DAT_004790d4
};

// 004091fd, exported as _ljngame_mcurou. This is the scheduled full game
// cleanup: ganghouse tax/eviction, room item sweep, player timer and item
// cleanup, buffer flush, and disbanded-gang record deletion.
void ljngame_mcurou(CleanupServices services, GameCleanupRuntime &runtime, CleanupSettings settings = {});

} // namespace wccmmud
