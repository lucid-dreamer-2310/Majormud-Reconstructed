#include "global_command_methods.hpp"

namespace wccmmud
{

    // 00404e2d. sameas supplies the host's case-insensitive comparison semantics.
    bool invalid_global(const char *command, const InvalidGlobalNames &invalidNames, TextPrimitives &text)
    {
        for (const auto *invalid : invalidNames)
        {
            if (invalid && text.sameas(command, invalid) != 0)
            {
                return true;
            }
        }
        return false;
    }

    // 004697a8. This intentionally calls every registered global handler; a
    // successful result does not terminate the scan in the native loop.
    bool cmd_global(PlayerRecord *player, GlobalCommandRuntime &runtime)
    {
        if (!player || runtime.argumentCount() < 2)
        {
            return false;
        }

        runtime.rstrin();
        runtime.copyArgumentToInput(1);
        runtime.parsin();

        constexpr std::uint32_t fullscreenFlag = 0x10U;
        constexpr std::uint32_t processingGlobalFlag = 0x2000U;
        const bool fullscreenCapable = (player->flagsAt7D4 & 0x10U) != 0;

        if (fullscreenCapable)
        {
            leave_fullscreen_host_mode(runtime.currentUser(), runtime);
            runtime.transmit(runtime.currentUser(), {});
            runtime.append("\r\n");
            runtime.tell_user(runtime.currentUser());
            runtime.fullscreenState(runtime.currentUser()).flagsAt00 &= ~fullscreenFlag;
        }

        if (invalid_global(runtime.argument(0), runtime.invalidGlobalNames(), runtime))
        {
            return false;
        }

        runtime.currentHostFlags() &= ~processingGlobalFlag;

        bool handled = false;
        for (int index = 0; index < runtime.globalHandlerCount(); ++index)
        {
            const int result = runtime.callGlobalHandler(index);
            if (result == -2)
            {
                runtime.tell_user(runtime.currentUser());
                handled = true;
            }
            else if (result == -1)
            {
                handled = true;
            }
            else if (result != 0)
            {
                runtime.injectCarriageReturn();
                handled = true;
            }
        }

        // The original rereads the player capability after the callback scan.
        // A callback may change it while fullscreen mode is suspended.
        if ((player->flagsAt7D4 & 0x10U) != 0)
        {
            enter_fullscreen_host_mode(runtime.currentUser(), runtime);
            runtime.fullscreenState(runtime.currentUser()).flagsAt00 |= fullscreenFlag;
        }
        runtime.currentHostFlags() |= processingGlobalFlag;
        return handled;
    }

} // namespace wccmmud
