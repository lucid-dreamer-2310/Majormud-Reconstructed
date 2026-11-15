#pragma once

#include "exit_updates.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    class ExitActionRuntime : public RoomBroadcast,
                              public PlayerRecords,
                              public RoomRecords,
                              public GameSessions,
                              public ExitUpdateScheduler
    {
        public:
            // The native runtime stores this mode in the first byte of each 20-byte
            // per-user entry. Any nonzero value enables the action/exit trace; mode 3
            // also enables buffer statistics.
            virtual std::uint8_t diagnosticMode(int user) const = 0;
            virtual bool bufferDiagnosticsEnabled() const = 0;
            virtual void appendNameFormat(std::string_view format, const char *name) = 0;
            virtual void appendDirectionFormat(std::string_view format, std::string_view direction) = 0;
            virtual void moveUser(int user, std::int32_t direction, std::int32_t mode) = 0;
            // Kept separate from other runtime interfaces because reconstructed
            // move_monster adapters currently expose different return types.
            virtual void moveMonsterForExit(std::uint32_t monster, std::int32_t direction, int targetUser,
                                            bool option) = 0;
            virtual void prfPrompt(int user) = 0;
            virtual void resetMessageBank() = 0;
            virtual void displayBufferStatistics() = 0;
    };

    // Recovered semantic name for FUN_0046c573.
    void perform_exit_action(RoomRecord *room, std::uint32_t messageNumber, std::int32_t actionNumber,
                             std::int32_t exit, ExitUpdateQueue &updates, MessageCache &messages,
                             ExitActionRuntime &runtime);

} // namespace wccmmud
