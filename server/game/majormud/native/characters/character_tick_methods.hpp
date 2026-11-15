#pragma once

#include "active_user_methods.hpp"
#include "command_methods.hpp"
#include "game_methods.hpp"
#include "fullscreen_host_methods.hpp"
#include "player_methods.hpp"
#include "related_methods.hpp"
#include "runtime_helpers.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    // Host operations used by the per-player timer tick. The records, session
    // predicates, output buffer, pending-command executor, and leave cleanup use
    // their existing semantic interfaces; only BBS-specific state transitions
    // remain as explicit adapter calls.
    class CharacterTickRuntime : public PendingCommandRuntime,
                                 public GameSessions,
                                 public PlayerRecords,
                                 public RoomRecords,
                                 public ClassRecords,
                                 public UserLeaveRuntime,
                                 public TextVariableRuntime
    {
        public:
            virtual void prf_prompt(int user) = 0;
            // These calls preserve the native move_user result. drag_user and sneak
            // leave that call's AL value in EAX, which this caller tests afterward.
            virtual bool move_user(int user, std::int32_t destination, int mode) = 0;
            virtual bool sneak_user(int user, std::int32_t destination) = 0;
            virtual bool drag_user(int user, int draggedUser, std::int32_t destination) = 0;
            virtual void unlock_user(int user, int flags) = 0; // btulok(user, 0)
            virtual void stop_polling(int user) = 0;
            virtual void save_player(int user) = 0;
            virtual FullscreenHostRuntime &fullscreen_host() = 0;
            virtual void transmit(int user, std::string_view bytes) = 0;
            virtual void set_host_substate(int user, std::int32_t substate) = 0;
            virtual void set_host_module(int user, std::int32_t module) = 0;
            // Reads usroff(user)->byte at +1, bit 0x40.
            virtual bool logout_broadcast_allowed(int user) const = 0;
            virtual void set_game_message_bank() = 0;
            virtual void print_game_message(std::uint16_t messageNumber) = 0;
            virtual void reset_message_bank() = 0;
            virtual void tell_game(int excludedUser, std::int32_t argument2, std::uint8_t argument3,
                                   std::uint8_t argument4) = 0;
            virtual void clear_player(int user) = 0;
            virtual void tell_room(std::uint32_t map, std::uint32_t room, int argument3, int argument4, int argument5,
                                   std::uint8_t argument6, std::uint8_t argument7, std::uint8_t argument8) = 0;

            // Children of the tick reached through this runtime by default; the original-DLL runner records them.
            virtual int directionPlayerTravelling(int trackedUser, int viewerUser)
            {
                return direction_player_travelling(trackedUser, viewerUser, *this, *this);
            }

            virtual void cleanupWhenUserLeaves(int user)
            {
                cleanup_when_user_leaves(user, *this, *this);
            }

            virtual void leaveFullscreenHostMode(int user)
            {
                leave_fullscreen_host_mode(user, fullscreen_host());
            }

            virtual void unpauseFullscreenUser()
            {
                unpause_fullscreen_user(*this);
            }

            virtual void rebuildActiveUserOrder(ActiveUserListState &userList)
            {
                rebuild_active_user_order(*this, *this, userList);
            }

            virtual void executePendingCommand(int user, PendingCommands &pendingCommands)
            {
                execute_pending_command(user, pendingCommands, *this);
            }
    };

    // Recovered from 00422b6b. One invocation advances rest, meditation, daze,
    // command-delay, and queued-exit state for a single active player record.
    void fast_update_character(int user, PendingCommands &pendingCommands, ActiveUserListState &userList,
                               CharacterTickRuntime &runtime);

} // namespace wccmmud
