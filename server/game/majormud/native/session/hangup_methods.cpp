#include "hangup_methods.hpp"

#include <algorithm>
#include <iterator>
#include <string>

namespace wccmmud
{
    namespace
    {

        bool protectedOnDisconnect(const ItemRecord &item)
        {
            if (std::find(std::begin(item.abilityIds), std::end(item.abilityIds), 100) != std::end(item.abilityIds))
            {
                return true;
            }
            // The native loop iterates 21 words: the 21st is default uses at +0x31e.
            return static_cast<std::uint16_t>(item.defaultUsesAt31E) == 100;
        }

        void applyLogoutLoss(int user, PlayerRecord &player, const HangupSettings &settings, HangupRuntime &runtime)
        {
            if (player.healthAtB0 < 1)
            {
                player.healthAtB0 = static_cast<std::int16_t>(static_cast<std::uint16_t>(player.healthAtB0) +
                                                              static_cast<std::uint16_t>(settings.recoveryHitPoints));
            }
            else
            {
                const auto maximum = static_cast<std::int16_t>(player.maximumHitPoints);
                auto lower = maximum * settings.minimumLossPercent / 100;
                const auto upper = maximum * settings.maximumLossPercent / 100;
                lower = std::min(lower, upper);
                auto damage = runtime.genrdn(0, (upper - lower) + 1) + lower;
                if (damage < 0)
                {
                    damage = 0;
                }
                player.healthAtB0 = static_cast<std::int16_t>(static_cast<std::uint16_t>(player.healthAtB0) -
                                                              static_cast<std::uint16_t>(damage));
            }

            int lost = 0;
            for (std::size_t slot = 0; slot < 100 && lost < settings.maximumItemsLost; slot += 2)
            {
                const auto itemId = player.inventoryItems[slot];
                if (itemId == 0)
                {
                    continue;
                }
                const auto *item = runtime.get_item_data(itemId);
                if (!item)
                {
                    continue;
                }
                const auto uses = static_cast<std::int32_t>(player.inventoryUses[slot]);
                if (protectedOnDisconnect(*item))
                {
                    continue;
                }
                std::int32_t selectedUses = uses;
                // 0040900d reloads the inventory slot after get_item_data. The item
                // record's discard flag and number are read after removal, not cached.
                runtime.removeItemFromInventory(user, player.inventoryItems[slot], selectedUses);
                if (item->discardOnDisconnectAt42C != 0 ||
                    runtime.addItemToRoom(player.roomNumber, player.mapNumber, item->number, false, selectedUses) != -1)
                {
                    ++lost;
                }
            }

            std::int32_t keyUses = 0;
            for (std::size_t slot = 0; slot < 50 && lost < settings.maximumItemsLost; slot += 2)
            {
                const auto itemId = player.keyItems[slot];
                if (itemId == 0)
                {
                    continue;
                }
                const auto *item = runtime.get_item_data(itemId);
                if (!item)
                {
                    continue;
                }
                if (!protectedOnDisconnect(*item))
                {
                    runtime.removeItemFromInventory(user, player.keyItems[slot], keyUses);
                    if (item->discardOnDisconnectAt42C == 0)
                    {
                        runtime.addItemToRoom(player.roomNumber, player.mapNumber, item->number, false, keyUses);
                    }
                }
                // TODO: native behavior — 004090ff counts a loaded key even when its
                // protection prevented removal, or placing it in the room failed.
                ++lost;
            }
        }

    } // namespace

    // 00408d9a. The host calls this when a user hangs up. The ordinary character
    // save occurs before its host-state gates; a second cleanup branch runs for
    // users marked for disconnect after the game announcement.
    void ljngame_huprou(int user, AutocombatState &combat, const HangupSettings &settings, HangupRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        runtime.clearForgetList(user);
        runtime.savePlayer(user);

        const bool activeHost = runtime.hasCurrentHostUser() && runtime.currentHostModule() == runtime.gameModule() &&
                                (runtime.currentHostFlags() & 0x04u) == 0 &&
                                (runtime.offHostFlags(user) & 0x04u) == 0 && player && player->bbsName[0] != '\0' &&
                                runtime.offHostSubstate(user) >= 0x82;
        if (activeHost)
        {
            auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
            clear_search_flags(player, room);
            // The safe-room flag gates these combat reads. Policy two performs
            // its own reads below, even if this gate already tested combat.
            const bool safeRoom = room && (((room->flagsAt564 & 0x01u) != 0 && !is_inside_autocombat(user, combat) &&
                                            !is_being_attacked(user, combat, runtime)) ||
                                           (room->roomType == 5 && settings.arenaRoomExemption));
            if (!safeRoom)
            {
                const bool lose = settings.lossPolicy == 1 ||
                                  (settings.lossPolicy == 2 &&
                                   (is_inside_autocombat(user, combat) || is_being_attacked(user, combat, runtime))) ||
                                  (settings.lossPolicy == 3 && is_in_pvp_combat(user, combat, runtime));
                if (lose)
                {
                    applyLogoutLoss(user, *player, settings, runtime);
                }
                // 0040911a reads the room after the item callbacks.
                if (room && room->returnRoomOnDisconnectAt570 != 0)
                {
                    player->roomNumber = room->returnRoomOnDisconnectAt570;
                }
                player->flagsAt6F4 |= 0x0020u;
            }
            else if (room->returnRoomOnDisconnectAt570 != 0)
            {
                player->roomNumber = room->returnRoomOnDisconnectAt570;
            }
            // Complete original string at 0047cbfd, including bright white.
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                           "\x1b[[\x1b[1;37m| \b \b \b \b]");
            runtime.append(std::string(player->name) + " just disconnected!!!\r");
            runtime.tellGame(user, 1, 1, 0xff);
            runtime.checkKillUser(*player, user);
        }

        if (player && player->bbsName[0] != '\0' && player->effectiveStrength != 5 &&
            (player->flagsAt700 & 0x2000u) != 0)
        {
            runtime.cleanupWhenUserLeaves(user);
            runtime.savePlayer(user);
            runtime.clearPlayer(user);
            runtime.rebuildActiveUserOrder();
        }
        runtime.clearPlayer(user);
        runtime.setRuntimeState(user, 0);
    }

} // namespace wccmmud
