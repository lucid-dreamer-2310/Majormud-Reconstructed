#include "name_validation_polling.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view kWhite = "\x1b[[\x1b[1;37m| \b \b \b \b]";
        constexpr std::string_view kErasePrompt = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view kSysopPrompt = "\x1b[1;30m[\x1b[0mMAJORMUD\x1b[1;30m]\x1b[0m: ";
        constexpr std::string_view kResetWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";

        void rejectName(int user, const PlayerRecord &player, NameValidationRuntime &runtime)
        {
            // Two native prfs; the name table is restored after polling stops.
            runtime.append("\bYou may not use " + std::string(player.name) + " as your name.\r");
            runtime.append("Please enter a new name: ");
            runtime.tell_user(user);
            runtime.setHostModuleToGame(user);
            runtime.setHostSubstate(user, 0x15);
            runtime.stopPolling(user);
            runtime.restoreNameTable();
        }

        bool scanOneName(PlayerRecord &player, NameValidationTable table, NameValidationRuntime &runtime,
                         bool &rejected)
        {
            const bool playerTable = table == NameValidationTable::player;
            const auto finish = [&]
            {
                player.validationScanPositionAt7CC = 0;
                if (playerTable)
                {
                    player.flagsAt7C8 &= 0xfffeu;
                }
            };

            runtime.selectNameTable(table);
            if (player.validationScanPositionAt7CC == 0)
            {
                if (!runtime.firstNameRecord())
                {
                    if (playerTable)
                    {
                        player.publicValueAt7C6 = static_cast<std::int16_t>(runtime.today());
                    }
                    finish();
                    runtime.restoreNameTable();
                    return !playerTable;
                }
                player.validationScanPositionAt7CC = runtime.currentNamePosition();
                runtime.restoreNameTable();
                return false;
            }

            if (!runtime.nameRecordAt(player.validationScanPositionAt7CC, table))
            {
                finish();
                runtime.restoreNameTable();
                return !playerTable;
            }
            // A null scanned name means the block holds no record; the DLL skips the comparison.
            const auto scanned = runtime.currentScannedName(table);
            if (scanned.data() != nullptr && runtime.sameName(player.name, scanned))
            {
                rejected = true;
                return false;
            }
            if (runtime.nextNameRecord())
            {
                player.validationScanPositionAt7CC = runtime.currentNamePosition();
            }
            else
            {
                finish();
            }
            runtime.restoreNameTable();
            return !playerTable && player.validationScanPositionAt7CC == 0;
        }

        void finishDiagnostic(NameValidationRuntime &runtime)
        {
            runtime.updateDiagnosticDisplay(0x0b);
        }

    } // namespace

    void ljngame_validate_name_polling(NameValidationState &state, NameValidationRuntime &runtime)
    {
        runtime.updateDiagnosticDisplay(0x0e);
        const int user = runtime.currentUser();
        auto *player = runtime.playerForUser(user);
        if (!player)
        {
            runtime.append("Error\r");
            runtime.tell_user(user);
            runtime.setHostModuleToGame(user);
            runtime.setHostSubstate(user, 0x38);
            runtime.stopPolling(user);
            finishDiagnostic(runtime);
            return;
        }

        runtime.waitCycle();
        runtime.tell_user(user);
        const auto table = (player->flagsAt7C8 & 1u) ? NameValidationTable::player : NameValidationTable::knownMonster;
        bool rejected = false;
        const bool namesChecked = scanOneName(*player, table, runtime, rejected);
        if (rejected)
        {
            rejectName(user, *player, runtime);
            finishDiagnostic(runtime);
            return;
        }
        if (!namesChecked)
        {
            finishDiagnostic(runtime);
            return;
        }

        int activeUsers = 0;
        for (int terminal = 0; terminal < runtime.terminalCount(); ++terminal)
        {
            if (runtime.isActiveGameUser(terminal))
            {
                ++activeUsers;
            }
        }
        player->flagsAt700 |= 0x2000u;
        runtime.setHostModuleToGame(user);
        runtime.setHostSubstate(user, 0x82);
        runtime.savePlayer(user);

        if (activeUsers < runtime.maximumConcurrentGameUsers())
        {
            if (!runtime.hostUserIsHidden(user))
            {
                runtime.append(kErasePrompt);
                runtime.announceEnteredRealm(user, player->name);
            }
            runtime.append("\b");
            runtime.enterFullscreenHostMode(user);
            runtime.showStatus(user);
            runtime.appendPrompt(user);
            runtime.tell_user(user);
            runtime.stopPolling(user);
            runtime.beginGameUserPolling(user);
            runtime.rebuildActiveUserList();
        }
        else
        {
            runtime.append(kWhite);
            runtime.append("\rWe're sorry, but the game is currently full.\r");
            runtime.append("Please ask your sysop to upgrade his/her user license!\r\r");
            runtime.append(kSysopPrompt);
            runtime.append(kResetWhite);
            runtime.tell_user(user);
            if (!state.capacityErrorReported)
            {
                state.capacityErrorReported = true;
                runtime.internalError("Too many users");
            }
            runtime.setHostModuleToGame(user);
            runtime.setHostSubstate(user, 0x38);
            runtime.stopPolling(user);
        }
        finishDiagnostic(runtime);
    }

} // namespace wccmmud
