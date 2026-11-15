#pragma once

#include "character_methods.hpp"
#include "player_methods.hpp"
#include "session_callbacks.hpp"

#include <string_view>
#include <stdexcept>

namespace wccmmud
{

    // Native 00421112 faults when the ATTACK branch has no room. Surface that
    // boundary instead of silently repeating another command or invoking C++ UB.
    class AutoplayRoomFault final : public std::runtime_error
    {
        public:
            AutoplayRoomFault() : std::runtime_error("Original AutoPlay ATTACK accessed a missing room at 00421112")
            {
            }
    };

    class AutoplayRuntime : public BufferedGameOutput, public DiagnosticDisplayRuntime
    {
        public:
            virtual int terminalCount() const = 0;
            virtual std::string_view hostInput() const = 0;
            virtual void setHostInput(std::string_view command) = 0;
            virtual void parseHostInput() = 0;
            virtual void selectCurrentUser(int user) = 0;
            virtual void handleHostInput() = 0;
            virtual char sayPrefix() const = 0;  // native byte 00482d14
            virtual char yellPrefix() const = 0; // native byte 00482d15
    };

    // Recovered name for FUN_00420f9e. The flags live in EmulationState, while
    // WGServer still owns the shared input buffer and normal command dispatcher.
    void tick_autoplay(EmulationState &emulation, DiagnosticDisplayState &display, PlayerRecords &players,
                       RoomRecords &rooms, MonsterRecords &monsters, GameSessions &sessions,
                       const AutocombatState &combat, RandomSource &random, AutoplayRuntime &runtime);

} // namespace wccmmud
