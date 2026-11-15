#include "credit_methods.hpp"

#include <string>

namespace wccmmud
{

    // 00422675. Exempt users receive a configurable free-time allowance before
    // the host credit charge is attempted. Exhaustion follows different BBS paths
    // for active and present-but-not-active game users.
    void deduct_exempt_credits(int user, ExemptCreditRuntime &runtime)
    {
        // 00422681 performs lookup before reading usrnum or testing presence.
        PlayerRecord *player = runtime.get_player(user);
        const int savedCurrentUser = runtime.currentUser();
        if (!runtime.isPresentGameUser(user))
        {
            return;
        }
        const bool active = runtime.isActiveGameUser(user);

        PlayerRecord stored{};
        if (player &&
            (player->bbsName[0] == '\0' || player->effectiveStrength != 5 || (player->flagsAt700 & 0x2000u) == 0))
        {
            player = runtime.loadStoredPlayerForCredits(user, stored) ? &stored : nullptr;
        }

        if (runtime.exemptCreditCharge() <= 0)
        {
            return;
        }
        if (player)
        {
            const auto elapsed = static_cast<std::int32_t>(player->publicValueAt706) / 2;
            if (elapsed < runtime.freeExemptMinutes())
            {
                return;
            }
        }
        if (runtime.hasCreditExemptionKey())
        {
            return;
        }
        // 00422755 rereads the charge after haskey; it is not an entry snapshot.
        if (runtime.deductCredits(user, runtime.exemptCreditCharge(), true, true))
        {
            return;
        }
        if (runtime.hasOperatorCreditKey())
        {
            return;
        }

        if (active)
        {
            runtime.savePlayer(user);
            runtime.exitFullscreen(user);
        }
        // Four native prf calls.
        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                       "\x1b[[\x1b[1;31m| \b \b \b \b]");
        runtime.append("You have run out of credits for Major Mud.\r");
        runtime.append("\r\x1b[1;30m[\x1b[0mMAJORMUD\x1b[1;30m]\x1b[0m: ");
        runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
        runtime.tell_user(user);

        if (!active)
        {
            runtime.handleExpiredInactiveUser(user, savedCurrentUser, "x");
        }
        else
        {
            runtime.stopPolling(user);
            runtime.scheduleCreditDisconnect(user);
            if (!runtime.departureAnnouncementSuppressed(user))
            {
                runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
                // One native prf: "%s just left the Realm.\r" with the player's first name. Without a player
                // record the DLL formats the name from address 0x1e (a null-pointer read); the C++ prints no name.
                runtime.append(std::string(player ? player->name : "") + " just left the Realm.\r");
                runtime.tellGame(user);
            }
        }
        runtime.rebuildActiveUserList();
    }

} // namespace wccmmud
