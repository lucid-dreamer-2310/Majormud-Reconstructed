#pragma once

#include "active_user_methods.hpp"
#include "runtime_helpers.hpp"
#include "scheduler_methods.hpp"
#include <functional>
#include <memory>
#include <string>

namespace wccmmud::runtime
{
    class WorldRuntime;
    struct PlayerCommandHost;

    // Process-owned state; never recreate the save cursor for each callback.
    struct BackgroundHostState
    {
            CharacterSaveState characters;
            ActiveUserListState users;
    };

    struct BackgroundHostServices
    {
            std::function<void(int)> phase;
            std::function<void(std::int32_t, KickCallback)> hostKick;
            // Synchronize compatibility views before another host operation may read
            // them. The result is WorldRuntime::tickCharacter's existing death result.
            std::function<void(int, int)> characterResult;
            std::function<void(bool)> messageBank;
            // WG byenow owns its terminal operations and consumes the shared prf buffer.
            std::function<void(int, std::uint32_t, std::string &)> byeNow;
    };

    // Binds recovered background methods to the same world, terminal slots and
    // pending output as foreground commands. All arguments outlive the adapter.
    std::unique_ptr<InactivityRuntime> makeWorldBackgroundRuntime(WorldRuntime &, RandomSource &, PlayerCommandHost &,
                                                                  BackgroundHostState &, BackgroundHostServices &,
                                                                  std::string &pendingOutput);
} // namespace wccmmud::runtime
