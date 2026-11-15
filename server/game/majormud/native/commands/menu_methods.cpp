#include "menu_methods.hpp"

#include <string>

namespace wccmmud
{

    // 00472ae8.
    void prf_menu(int user, MudAddonRegistry &addons, MainMenuRuntime &runtime)
    {
        std::int32_t minutesLeft = 0;
        runtime.selectGameMessageBlock();
        runtime.appendMessage(8, "1.11p-WG3NT (Dec 30 2005 14:20:26)");

        if (runtime.canUserChangeRace(runtime.userAccount(user), minutesLeft))
        {
            runtime.append(runtime.raceAndClassChangeEnabled()
                               ? "\x1b[1;30m[\x1b[37mCHANGERACE\x1b[30m] . \x1b[0mRace/Class Change"
                               : "\x1b[1;30m[\x1b[37mCHANGERACE\x1b[30m] . \x1b[0mRace Change");
            if (minutesLeft > 0)
            {
                runtime.append(" [");
                runtime.append(std::to_string(minutesLeft));
                runtime.append(" game minutes left]");
            }
            else
            {
                runtime.append(" [Last chance]");
            }
            runtime.append("\r\r");
        }

        append_addon_menus(addons);
        if (runtime.userIsSysop(user))
        {
            runtime.append("\x1b[1;30m[\x1b[37mSYSOP\x1b[30m] . "
                           "\x1b[0mFor Sysop Menu\r\r");
        }
        if (runtime.tournamentMode() == 2)
        {
            runtime.append("*** MajorMUD Tournament Play enabled! ***\r");
        }
        runtime.appendMessage(9);
        runtime.resetMessageBlock();
    }

} // namespace wccmmud
