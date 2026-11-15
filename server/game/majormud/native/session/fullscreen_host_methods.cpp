#include "fullscreen_host_methods.hpp"

namespace wccmmud
{

    namespace
    {
        constexpr std::uint32_t hostFullscreenFlag = 0x10U;
        constexpr std::uint32_t playerFullscreenCapability = 0x10U;
    } // namespace

    // 0046e307. The native code sends the screen clear separately, then builds
    // and sends the scroll-region setup as one exact-count transfer.
    void enter_fullscreen_host_mode(int user, FullscreenHostRuntime &runtime)
    {
        const auto *player = runtime.get_player(user);
        if (!player || (player->flagsAt7D4 & playerFullscreenCapability) == 0)
        {
            return;
        }

        send_host_control_0x91(user, runtime);
        runtime.setTrigger(user, 20);
        runtime.fullscreenState(user).flagsAt00 |= hostFullscreenFlag;

        runtime.append("\x1b[2J");
        runtime.transmitBufferedExact(user);
        runtime.clrprf();

        runtime.append("\x1b[1;24r");
        runtime.append("\x1b[1;1f");
        runtime.append("\n\n\n\n\n\n\n\n\n\n"
                       "\n\n\n\n\n\n\n\n\n\n");
        runtime.append("\n");
        runtime.append("\x1b[1;24r\x1b[23;1H\x1b[22;24r");
        runtime.append("\x1b[23B");
        runtime.transmitBufferedExact(user);
        runtime.clrprf();
    }

    // 0046e3ed. The final zero-length exact transfer and output-pointer rewind
    // are observable host operations and are retained explicitly.
    void leave_fullscreen_host_mode(int user, FullscreenHostRuntime &runtime)
    {
        const auto *player = runtime.get_player(user);
        if (!player || (player->flagsAt7D4 & playerFullscreenCapability) == 0)
        {
            return;
        }

        runtime.setTrigger(user, 0);
        runtime.closeUser(user);
        send_host_control_0x90(user, runtime);

        auto &host = runtime.fullscreenState(user);
        host.fieldAt54 = 0;
        host.flagsAt00 &= ~hostFullscreenFlag;

        runtime.append("\x1b[1;24r\x1b[2J");
        runtime.transmitBuffered(user);
        runtime.transmitExact(user, {});
        runtime.rewindOutput();
    }

} // namespace wccmmud
