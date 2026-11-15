#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace wccmmud
{

    struct ActiveUserListState
    {
            std::size_t displayNameWidth = 5; // DLL 004790d0
            // Per-terminal alphabetical position. -1 is absent and -2 is awaiting
            // assignment, matching the DLL's 20-byte runtime entry at +8.
            std::vector<std::int32_t> sortedPositions;
    };

    // Recovered semantic name for FUN_0046ba91.
    void assign_active_user_sort_positions(PlayerRecords &players, ActiveUserListState &state);
    // Recovered semantic name for FUN_0046b9f7.
    void rebuild_active_user_order(GameSessions &sessions, PlayerRecords &players, ActiveUserListState &state);

    class RemoteUserEntryRuntime : public GameSessions, public BufferedGameOutput
    {
        public:
            virtual void loadPlayer(int user) = 0;
            virtual void setRuntimeState(int user, std::uint8_t state) = 0;
            virtual void tellGame(int excludedUser, std::int32_t argument2, std::uint8_t argument3,
                                  std::uint8_t argument4) = 0;
    };

    // Recovered semantic name for FUN_0046e764.
    void ensure_remote_user_entered(int user, PlayerRecords &players, ActiveUserListState &listState,
                                    RemoteUserEntryRuntime &runtime);

} // namespace wccmmud
