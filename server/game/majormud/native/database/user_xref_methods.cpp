#include "user_xref_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view kErasePrompt = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view kSysopPrompt = "\r\x1b[1;30m[\x1b[0mMAJORMUD Sysop\x1b[1;30m]\x1b[0m: ";
        constexpr std::string_view kWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";

        void finishScan(int user, UserCleanupScanRuntime &runtime)
        {
            runtime.append("\bDone Checking Users\r");
            runtime.stopPolling(user);
            runtime.append(kSysopPrompt);
            runtime.append(kWhite);
            runtime.tell_user(user);
            runtime.setHostSubstate(user, 11);
        }

    } // namespace

    void xref_users_polling_routine(UserCleanupScanState &state, UserCleanupScanRuntime &runtime)
    {
        const int user = runtime.currentUser();
        if (runtime.hostSubstate(user) != 16)
        {
            return;
        }

        if (state.deletionPending)
        {
            state.deletionPending = false;
            if (state.deletionConfirmed)
            {
                runtime.append("Deleting " + state.currentAccount + "\rChecking for deleted users:  ");
                runtime.tell_user(user);
                runtime.deleteOfflineUser(state.currentAccount);
            }
        }
        if (!state.suppressWaitCycle)
        {
            runtime.prfWaitCycle();
            runtime.tell_user(user);
        }
        runtime.tell_user(user);

        runtime.selectPlayerBlock();
        const auto *player = runtime.nextPlayer(state.currentAccount);
        if (!player)
        {
            finishScan(user, runtime);
            runtime.restoreBlock();
            return;
        }
        state.currentAccount = player->bbsName;
        runtime.selectAccountBlock();
        XrefAccountView account;
        if (!runtime.accountFor(state.currentAccount, account))
        {
            runtime.append("\b\rCannot find " + state.currentAccount + " -- Delete? ");
            runtime.tell_user(user);
            runtime.setHostSubstate(user, 17);
            state.deletionPending = true;
            runtime.restoreBlock();
            runtime.restoreBlock();
            return;
        }

        const auto lastPlayedDate = static_cast<std::uint16_t>(player->publicValueAt7C6);
        const int inactiveDays = runtime.daysSince(lastPlayedDate);
        const bool keep = state.minimumLifeMinutes <= player->characterLifeAt7C0 &&
                          inactiveDays <= state.maximumInactiveDays &&
                          state.minimumExperience <= player->legacyExperience;
        if (!keep)
        {
            runtime.append(kErasePrompt);
            runtime.append("\rUser " + std::string(player->bbsName) + ", game-id " + player->name + "\r");
            runtime.append("Total Time played: " + std::to_string(player->characterLifeAt7C0) + " minutes\r");
            runtime.append("Last played on " + runtime.dateText(lastPlayedDate) + " (" + std::to_string(inactiveDays) +
                           " days ago)\r");
            runtime.append("Last logged in on " + account.lastLoginDate + " (" +
                           std::to_string(account.daysSinceLastLogin) + " days ago)  BBS Class: " + account.bbsClass +
                           "/" + account.bbsSubClass + "\r");
            runtime.append("Current experience: " + std::to_string(player->legacyExperience) + "\r");
            runtime.append("Delete this user? (THERE IS NO UNDO) :");
            runtime.tell_user(user);
            runtime.setHostSubstate(user, 17);
            state.deletionPending = true;
        }
        runtime.restoreBlock();
        runtime.restoreBlock();
    }

} // namespace wccmmud
