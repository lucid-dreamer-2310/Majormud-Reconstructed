#pragma once

#include "game_methods.hpp"
#include "native_scalar.hpp"
#include "sysop_bulletin.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    // Semantic view of the two fields touched in the host's 0xc0-byte per-user
    // entry. tell_user uses +0x54 as its retained cursor; session input also resets it.
    struct FullscreenHostUserState
    {
            NativeScalar<std::uint32_t> flagsAt00 = 0;
            NativeScalar<std::uint32_t> fieldAt54 = 0;
    };

    class FullscreenHostRuntime : public PlayerRecords, public HostControlOutput
    {
        public:
            virtual FullscreenHostUserState &fullscreenState(int user) = 0;
            virtual void setTrigger(int user, int trigger) = 0;
            virtual void closeUser(int user) = 0;

            // Entry passes the current prf buffer and strlen(buffer) to btuxct. Exit
            // uses btuxmt, then makes a zero-length btuxct call and rewinds prfptr.
            virtual void transmitBufferedExact(int user) = 0;
            virtual void transmitBuffered(int user) = 0;
            virtual void transmit(int user, std::string_view bytes) = 0;
            virtual void transmitExact(int user, std::string_view bytes) = 0;
            virtual void rewindOutput() = 0;
    };

    // Recovered semantic names for FUN_0046e307 and FUN_0046e3ed.
    void enter_fullscreen_host_mode(int user, FullscreenHostRuntime &runtime);
    void leave_fullscreen_host_mode(int user, FullscreenHostRuntime &runtime);

} // namespace wccmmud
