#include "session_callbacks.hpp"

#include <array>
#include <cstring>
#include <iomanip>
#include <sstream>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto gamePrompt = "\r\x1b[1;30m[\x1b[0mMAJORMUD\x1b[1;30m]\x1b[0m: ";

        std::string width_three(std::int32_t value)
        {
            std::ostringstream result;
            result << std::setw(3) << value;
            return result.str();
        }

    } // namespace

    // 004027fe. The final routine performs a synchronous cache save before closing
    // either message files or any of the fifteen open Btrieve database handles.
    void ljngame_finrou(const FinalizationState &state, const BufferAllocationState &buffers,
                        FinalizationRuntime &runtime)
    {
        if (state.automaticUpdateOpen)
        {
            runtime.closeUpdateDatabase();
        }
        save_buffers(0, buffers, runtime);
        for (const auto handle : state.messageFiles)
        {
            if (handle != 0)
            {
                runtime.closeMessageFile(handle);
            }
        }
        for (const auto handle : state.databases)
        {
            if (handle != 0)
            {
                runtime.closeDatabase(handle);
            }
        }

        if (state.recoveryIncomplete)
        {
            runtime.showStatus("MajorMUD - Notice", "Recovery not completed - leaving flag file");
        }
        else if (state.offlineRecoveryRequired)
        {
            runtime.showStatus("MajorMUD - Notice", "Offline recovery required - leaving flag file");
        }
        else if (runtime.fileExists("WCCRECOV.FLG"))
        {
            runtime.removeFile("WCCRECOV.FLG");
        }
        runtime.closeMudLog();
    }

    // 0040af71 (FUN_0040af71).
    void update_diagnostic_display(std::int32_t value, DiagnosticDisplayState &state, DiagnosticDisplayRuntime &runtime)
    {
        if (runtime.diagnosticDisplayEnabled())
        {
            const auto [column, row] = runtime.cursorPosition();
            constexpr std::array<std::string_view, 4> spinner = {"-", "\\", "|", "/"};
            if (state.spinnerFrame < spinner.size())
            {
                runtime.writeAt(0x2c, 0, spinner[state.spinnerFrame]);
            }
            ++state.spinnerFrame;
            if (state.spinnerFrame > 3)
            {
                state.spinnerFrame = 0;
            }
            runtime.writeAt(0x28, 0, width_three(state.previousValue));
            runtime.writeAt(0x2e, 0, width_three(value));
            runtime.writeAt(0x33, 0, width_three(runtime.currentUser()));
            runtime.locate(column, row);
        }
        state.previousValue = value;
    }

    // 00408d3c.
    bool ljngame_lofrou(DiagnosticDisplayState &display, LogoutRuntime &runtime)
    {
        update_diagnostic_display(0x10, display, runtime);
        runtime.clearForgetList(runtime.currentUser());
        runtime.cleanupWhenUserLeaves(runtime.currentUser());
        runtime.savePlayer(runtime.currentUser());
        runtime.clearPlayer(runtime.currentUser());
        runtime.setRuntimeState(runtime.currentUser(), 0);
        update_diagnostic_display(0x0b, display, runtime);
        return false;
    }

    // 0040a990.
    void ljngame_dlarou(const char *name, OfflineDeletionRuntime &runtime)
    {
        if (!runtime.offlineUserDatabaseAvailable() || !name)
        {
            return;
        }
        runtime.log(std::string("Deleting Mud user ") + name + "\n");
        runtime.deleteOfflineMudUser(name);
    }

    // 0040a9bc. Persistent side tables are removed before the player lookup. Item
    // callbacks receive user -1 in the DLL and mutate the loaded offline record.
    void delete_offline_mmud_user(const char *account, OfflineMudUserDeletionRuntime &runtime)
    {
        if (!account)
        {
            return;
        }
        runtime.deleteEvilPoints(account);
        runtime.deleteUserBankbooks(account);

        PlayerRecord player{};
        if (!runtime.loadOfflinePlayer(account, player))
        {
            return;
        }
        std::int32_t removedUses = 0; // output is ignored by the native caller
        for (std::size_t slot = 0; slot < 100; ++slot)
        {
            const auto item = player.inventoryItems[slot];
            if (item != 0)
            {
                runtime.removeInventoryItem(item, player, removedUses);
            }
        }
        for (std::size_t slot = 0; slot < 50; ++slot)
        {
            const auto item = player.keyItems[slot];
            if (item != 0)
            {
                runtime.removeInventoryItem(item, player, removedUses);
            }
        }

        // The assembly tests &player.gangNameAt6C8 for null, which is always true
        // for a successfully loaded record, so even an empty name is looked up.
        if (auto *gang = runtime.getGangData(player.gangNameAt6C8))
        {
            gang->dirty = 1;
            --gang->members;
            if (runtime.sameas(player.name, gang->leader) != 0)
            {
                gang->flagsAt50 |= 1u;
            }
        }

        // The DLL reacquires the record by account before deleting it.
        if (runtime.loadOfflinePlayer(account, player))
        {
            runtime.deleteLoadedOfflinePlayer(account, player);
        }
    }

    // 00404de0.
    void end_release_note_listing(ReleaseNoteRuntime &runtime)
    {
        auto &user = runtime.currentUserView();
        user.moduleAt18 = runtime.gameModule();
        user.substateAt1C = 0x38;
        runtime.setInputHandler(runtime.currentUser(), 0, 0x13);
        runtime.append(gamePrompt);
        runtime.append(clearWhite);
    }

    // 004600e3.
    void begin_user_xref(UserXrefState &state, UserXrefRuntime &runtime)
    {
        state.deletionPending = 0;
        runtime.currentUserSubstate() = 0x10;
        runtime.append(clearWhite);
        runtime.append("Checking for deleted users:  ");
        runtime.tell_user(runtime.currentUser());
        state.activeName[0] = '\0';
        runtime.beginPolling(runtime.currentUser(), UserXrefKind::deletedUsers);
    }

    // 00460143.
    void begin_user_item_xref(UserXrefState &state, UserXrefRuntime &runtime)
    {
        state.deletionPending = 0;
        runtime.currentUserSubstate() = 0x13;
        runtime.append(clearWhite);
        runtime.append("Checking for users with limited items:  \r ");
        runtime.tell_user(runtime.currentUser());

        if (std::strlen(state.activeName.data()) != 0)
        {
            runtime.append("Another sysop may already be checking for limited items.\r");
            runtime.append("It is strongly recommended that you both immediately exit this process\r");
            runtime.append("and have only ONE person enter it at a time or you may remove items\r");
            runtime.append("from the wrong person.\r");
            runtime.tell_user(runtime.currentUser());
        }

        state.activeName[0] = '\0';
        runtime.beginPolling(runtime.currentUser(), UserXrefKind::limitedItems);
    }

    // 004031d4.
    bool ljngame_lonrou(DiagnosticDisplayState &display, LogonRuntime &runtime)
    {
        update_diagnostic_display(0x0f, display, runtime);
        runtime.setMessageBank();
        if ((runtime.hostUserByte3() & 1) == 0)
        {
            runtime.appendMessage(0x4b, runtime.versionString());
            if (runtime.tournamentMode())
            {
                runtime.append("*** MajorMUD Tournament Play enabled! ***\r");
            }
            runtime.tell_user(runtime.currentUser());
        }
        runtime.clearPlayer(runtime.currentUser());
        runtime.resetLogonGameState(runtime.currentUser());
        runtime.resetMessageBank();
        update_diagnostic_display(0x0b, display, runtime);
        return false;
    }

    // 00408bac.
    void ljngame_stsrou(StatusInputRuntime &runtime)
    {
        switch (runtime.status())
        {
        case 3:
            if ((runtime.hostUserFlags() & 2) != 0)
            {
                runtime.setOutputEcho(runtime.currentUser(), false);
                runtime.clearHostUserFlags(2);
            }
            runtime.setInputLength(runtime.readInput(runtime.currentUser()));
            runtime.packInput();
            runtime.parseInput();
            if ((runtime.hostUserFlags() & 0x10) == 0 && !runtime.invalidGlobal())
            {
                runtime.handleInput();
            }
            return;
        case 4:
            runtime.handleCharacterInput(runtime.currentUser());
            return;
        case 5:
            runtime.setOutputEcho(runtime.currentUser(), false);
            return;
        default:
            runtime.defaultStatusHandler();
            return;
        }
    }

    // 00408c56.
    bool ljngame_injrou(InjectionRuntime &runtime)
    {
        const int target = runtime.otherUser();
        PlayerRecord *player = nullptr;
        if (target >= 0 && target < runtime.terminalCount())
        {
            player = runtime.get_player(target);
        }

        bool deliver = runtime.usroff(target).substateAt1C < 0x82;
        if (!deliver && player && player->pagingEnabledAt6E1 != 0)
        {
            player->pageCountAt6FD = static_cast<std::uint8_t>(player->pageCountAt6FD + 1);
            deliver = player->pageCountAt6FD <= player->maximumPagesAt6FE;
        }
        if (!deliver)
        {
            return false;
        }

        runtime.tell_user(target);
        if ((runtime.routeFlags(target) & 0x10) == 0)
        {
            runtime.setOutputEcho(target, true);
        }
        runtime.setHostUserFlag(target, 2);
        return true;
    }

} // namespace wccmmud
