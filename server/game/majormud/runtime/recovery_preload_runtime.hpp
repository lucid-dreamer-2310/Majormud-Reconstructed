#pragma once

#include <cstdint>
#include <functional>

namespace wccmmud
{
    class RandomSource;
    struct BufferPreloadState;

    namespace runtime
    {
        class WorldRuntime;
        class StartupUpdateSession;
        struct PlayerCommandHost;

        // Drain the stock native startup recovery scan before a deferred world is
        // exposed to players. The caller owns the marker and durable checkpoint gate.
        std::int32_t runStartupRecoveryPreload(WorldRuntime &world, RandomSource &random);
        // Use the same native scan with the recovery request clear on ordinary starts.
        // Both callers carry stage four's requested private save delay to ModuleClock.
        std::int32_t runStartupCleanPreload(WorldRuntime &world, RandomSource &random, bool *updateApplied = nullptr);
        // Run only the initial stock preload callback. Retain its update owner and
        // schedule the returned continuation on the module clock after initialization.
        std::int32_t openLiveCleanPreload(WorldRuntime &world, RandomSource &random, StartupUpdateSession &update);
        // Advance one live private timer callback. Continuations retain the native
        // process-global cursors in WorldRuntime and are scheduled by the host bridge.
        void runLivePreloadCallback(WorldRuntime &world, RandomSource &random, BufferPreloadState &state,
                                    PlayerCommandHost &host, StartupUpdateSession &update,
                                    const std::function<void(std::int32_t)> &schedulePreload,
                                    const std::function<void(std::int32_t)> &scheduleSave);

    } // namespace runtime
} // namespace wccmmud
