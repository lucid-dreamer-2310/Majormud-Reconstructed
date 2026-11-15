#include "user_item_xref_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view kErasePrompt = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view kSysopPrompt = "\r\x1b[1;30m[\x1b[0mMAJORMUD Sysop\x1b[1;30m]\x1b[0m: ";
        constexpr std::string_view kWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";

        void finishScan(int user, UserCleanupScanState &state, UserItemXrefRuntime &runtime)
        {
            runtime.append("\bDone Checking Users\r");
            runtime.stopPolling(user);
            runtime.append(kSysopPrompt);
            runtime.append(kWhite);
            runtime.tell_user(user);
            state.currentAccount.clear();
            runtime.setHostSubstate(user, 11);
        }

        void removeLimitedItems(PlayerRecord &player, UserItemXrefRuntime &runtime, RecordDatabase &owners,
                                ItemOwnerRuntime &ownerRuntime)
        {
            for (std::size_t slot = 0; slot < 100; ++slot)
            {
                const auto id = player.inventoryItems[slot];
                if (id == 0)
                {
                    continue;
                }
                auto *item = runtime.getItemForUpdate(id);
                if (!item || item->gameLimit == 0)
                {
                    continue;
                }
                player.carriedItemWeight = static_cast<std::uint16_t>(player.carriedItemWeight - item->weightAt2F2);
                player.inventoryItems[slot] = 0;
                player.inventoryUses[slot] = -1;
                for (auto &wornId : player.wornItems)
                {
                    if (wornId == item->number)
                    {
                        runtime.unequipItemAbilities(player, *item);
                        wornId = 0;
                    }
                }
                if (player.weaponHand == item->number)
                {
                    runtime.unequipItemAbilities(player, *item);
                    player.weaponHand = 0;
                }
                runtime.removeLogicalFromUser(*item, player, owners, ownerRuntime);
            }
            for (std::size_t slot = 0; slot < 50; ++slot)
            {
                const auto id = player.keyItems[slot];
                if (id == 0)
                {
                    continue;
                }
                auto *item = runtime.getItemForUpdate(id);
                if (!item || item->gameLimit == 0)
                {
                    continue;
                }
                player.carriedItemWeight = static_cast<std::uint16_t>(player.carriedItemWeight - item->weightAt2F2);
                player.keyItems[slot] = 0;
                player.keyUses[slot] = -2; // native byte pair 0xfe, 0xff
                for (auto &wornId : player.wornItems)
                {
                    if (wornId == item->number)
                    {
                        runtime.unequipItemAbilities(player, *item);
                        wornId = 0;
                    }
                }
                runtime.removeLogicalFromUser(*item, player, owners, ownerRuntime);
            }
        }

        bool hasLimitedItems(const PlayerRecord &player, UserItemXrefRuntime &runtime)
        {
            bool found = false;
            const auto describe = [&](std::uint32_t id)
            {
                if (id == 0)
                {
                    return;
                }
                const auto *item = runtime.getItemForUpdate(id);
                if (!item || item->gameLimit == 0)
                {
                    return;
                }
                runtime.append("\b" + std::string(player.bbsName) + ":" + item->name + " (" +
                               std::to_string(static_cast<std::uint16_t>(item->gameLimit)) + ") \r ");
                found = true;
            };
            for (const auto id : player.inventoryItems)
            {
                describe(id);
            }
            for (const auto id : player.keyItems)
            {
                describe(id);
            }
            return found;
        }

    } // namespace

    void xref_users_items_polling_routine(UserCleanupScanState &state, UserItemXrefRuntime &runtime,
                                          RecordDatabase &owners, ItemOwnerRuntime &ownerRuntime)
    {
        const int user = runtime.currentUser();
        if (runtime.hostSubstate(user) != 19)
        {
            return;
        }
        PlayerRecord scratch{}; // native clears its 0x7ec-byte scratch record

        if (state.itemRemovalPending)
        {
            state.itemRemovalPending = false;
            if (state.itemRemovalConfirmed)
            {
                if (runtime.onlineUserNumber(state.currentAccount) != -1)
                {
                    runtime.append(state.currentAccount + " is online - no action taken.\r");
                    runtime.append("Checking for users with limited items: \r ");
                    runtime.tell_user(user);
                }
                else
                {
                    runtime.append("Removing limited items from " + state.currentAccount + "\r");
                    runtime.append("Checking for users with limited items: \r ");
                    runtime.tell_user(user);
                    runtime.selectPlayerBlock();
                    const bool loaded = runtime.loadPlayerByAccount(state.currentAccount, scratch);
                    runtime.restoreBlock();
                    if (loaded)
                    {
                        removeLimitedItems(scratch, runtime, owners, ownerRuntime);
                        runtime.selectPlayerBlock();
                        if (runtime.reacquirePlayerForUpdate(state.currentAccount) && !runtime.updatePlayer(scratch))
                        {
                            runtime.append("ERROR Updating " + state.currentAccount + "!!!\r ");
                            runtime.tell_user(user);
                        }
                        runtime.restoreBlock();
                    }
                }
            }
        }

        runtime.prfWaitCycle();
        runtime.tell_user(user);
        runtime.selectPlayerBlock();
        const auto *player = runtime.nextPlayer(state.currentAccount);
        const PlayerRecord next = player ? *player : PlayerRecord{};
        runtime.restoreBlock();
        if (!player)
        {
            finishScan(user, state, runtime);
            return;
        }
        state.currentAccount = next.bbsName;
        if (!hasLimitedItems(next, runtime))
        {
            return;
        }

        const auto lastPlayedDate = static_cast<std::uint16_t>(next.publicValueAt7C6);
        runtime.append(kErasePrompt);
        runtime.append("\rUser " + std::string(next.bbsName) + ", game-id " + next.name + "\r");
        // The DLL looks the class name up before the race name.
        const auto className = runtime.className(next.classId);
        const auto raceName = runtime.raceName(next.raceId);
        runtime.append("Race " + raceName + ", Class " + className + ", EP " + std::to_string(next.legalScore) + "\r");
        runtime.append("Total Time played: " + std::to_string(next.characterLifeAt7C0) + " minutes\r");
        runtime.append("Last played on " + runtime.dateText(lastPlayedDate) + " (" +
                       std::to_string(runtime.daysSince(lastPlayedDate)) + " days ago)\r");
        runtime.append("Current experience: " + std::to_string(next.legacyExperience) + "\r");
        runtime.append("This user has at least one limited item in their possession.\r");
        runtime.append("Remove ALL limited items from this user? (THERE IS NO UNDO) :");
        runtime.tell_user(user);
        runtime.setHostSubstate(user, 18);
        state.itemRemovalConfirmed = false;
        state.itemRemovalPending = true;
    }

} // namespace wccmmud
