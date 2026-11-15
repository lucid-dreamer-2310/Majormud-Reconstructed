#pragma once

#include "player_command_runtime.hpp"
#include <memory>

namespace wccmmud::runtime
{

    std::uint32_t handleLifecycleCommand(WorldRuntime &world, PlayerRecord &player, int code, const std::string &line,
                                         RandomSource &random, PlayerCommandHost &host);

    // Called by the recovered state-0x86 password handler after native validation.
    // The terminal number is a stable host slot, not a copied one-player record.
    std::uint32_t commitLifecycleSuicide(WorldRuntime &world, int user, RandomSource &random, PlayerCommandHost &host);

    // Session entry passes a null supplied-player pointer to the native check.
    // This bridge resolves the actual terminal through the shared lifecycle view.
    std::uint32_t checkLifecycleDeath(WorldRuntime &world, int user, RandomSource &random, PlayerCommandHost &host);

    struct LifecycleDeathOutcome
    {
            std::uint32_t nativeResult = 0; // Original check_kill_user returns 0/1.
            bool playerCleared = false;     // Host lifetime observation, not native return2.
    };

    // Combat supplies its held record and owns PRF across this synchronous call.
    LifecycleDeathOutcome resolveSharedLifecycleDeath(WorldRuntime &world, PlayerRecord *suppliedPlayer, int user,
                                                      RandomSource &random, PlayerCommandHost &host,
                                                      std::string &pendingOutput);

    // Shared native cleanup callbacks for actual terminal slots. The supplied
    // print buffer remains shared across nested death/leave operations.
    std::unique_ptr<UserLeaveRuntime> makeUserLeaveServices(WorldRuntime &world, RandomSource &random,
                                                            PlayerCommandHost &host, int user, std::string &output);
    void cleanupSharedUser(WorldRuntime &world, int user, RandomSource &random, PlayerCommandHost &host);

} // namespace wccmmud::runtime
