#include "quit_command_methods.hpp"

#include "equipment_methods.hpp"
#include "related_methods.hpp"

#include <cstdio>
#include <cstring>
#include <string>

namespace wccmmud
{

    // 0046196c.
    std::uint32_t cmd_quit(PlayerRecord *player, AutocombatState &autocombat, PendingCommands &pending,
                           GangInvitationList &invitations, TextPrimitives &text, QuitCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        if (player->healthAtB0 <= 0)
        {
            runtime.append("You may not exit MajorMud while you are mortally wounded!\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        pause_fullscreen_user(runtime);
        if (is_inside_autocombat(runtime.currentUser(), autocombat))
        {
            display_autocombat_broken(runtime.currentUser(), false, runtime, runtime);
        }
        kill_autocombat(runtime.currentUser(), true, autocombat, runtime);

        runtime.append("You will exit after a period of silent meditation.\r.");
        runtime.tell_user(runtime.currentUser());
        add_delay(runtime.currentUser(), 6, runtime, runtime);
        if (!commands_pending(runtime.currentUser(), pending))
        {
            runtime.echonu(runtime.currentUser());
        }
        runtime.setUserLock(runtime.currentUser(), 0);

        player->flagsAt6F4 |= 0x0008U;
        player->movementBlockAt5F6 = 0;
        player->flagsAt6F4 &= 0xfffbU;
        clear_gang_invitations(runtime.currentUser(), nullptr, invitations, text);

        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
        runtime.append(player->name);
        runtime.append(" sits down and meditates.\r");
        runtime.tell_room(player->mapNumber, player->roomNumber, runtime.currentUser(), -1, 0, 1, 1, 0xff);
        return 2;
    }

    // 0046e968. The final-life branch deletes the character; otherwise the player
    // loses a life, retains protected items, and moves to the selected death room.
    std::uint32_t commit_suicide(int user, ItemDisposalState &disposalState, const CommitSuicideSettings &settings,
                                 CommitSuicideRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        std::int16_t specialTextBlock = 0;
        if (!player)
        {
            return 0;
        }

        std::uint32_t destinationMap = 1;
        std::uint32_t destinationRoom = player->legalScore < 40 ? settings.normalStartRoom : settings.evilStartRoom;

        runtime.suicideCleanupWhenUserLeaves(user);
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0002u);
        player->draggedUser = -1;
        player->lightItemSlotAt6BA = -1;
        player->lightAtCC = 0;
        player->itemEffectValueAt6B8 = 0;

        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (room)
        {
            room->dirty = 1;
            room->runicAt534 += player->runic;
            room->platinumAt538 += player->platinum;
            room->goldAt53C += player->gold;
            room->silverAt540 += player->silver;
            room->copperAt544 += player->copper;
            if (room->returnRoomOnDeathAt56C != 0)
            {
                destinationRoom = room->returnRoomOnDeathAt56C;
                destinationMap = room->mapNumber;
            }
            clear_search_flags(player, room);
        }
        // Retain the native write order even though all five values become zero.
        player->copper = 0;
        player->gold = 0;
        player->silver = 0;
        player->platinum = 0;
        player->runic = 0;

        const auto reportMissing = [&](const char *kind, std::uint32_t itemNumber)
        {
            char message[96]{};
            std::snprintf(message, sizeof message, "Sui:%s %d not found", kind, static_cast<std::int32_t>(itemNumber));
            runtime.internal_error(message, user);
        };
        // prf("Your %s has returned to its rightful place.\r", name): one prf.
        const auto tellReturned = [&](const ItemRecord &item)
        {
            runtime.append("Your " + std::string(item.name) + " has returned to its rightful place.\r");
            runtime.tell_user(user);
        };
        const auto reportDropFailure = [&](const ItemRecord &item)
        {
            if (!runtime.itemDropDiagnosticsEnabled())
            {
                return;
            }
            char message[192]{};
            std::snprintf(message, sizeof message, "Failed to drop %s%s in %d/%d",
                          item.gameLimit == 0 ? "" : "limited ", item.name,
                          static_cast<std::int32_t>(player->roomNumber), static_cast<std::int32_t>(player->mapNumber));
            runtime.internal_error(message, -1);
        };
        const auto removeAndDispose = [&](ItemRecord &item, std::uint32_t itemNumber, std::int32_t uses)
        {
            runtime.suicideRemoveLogical(item, *player);
            if (item.discardOnDisconnectAt42C != 0)
            {
                tellReturned(item);
                return;
            }
            if (runtime.suicideDisposeInRoom(player->roomNumber, player->mapNumber, itemNumber, uses, disposalState))
            {
                return;
            }
            if (runtime.suicideDisposeInTrail(itemNumber, uses, *player))
            {
                return;
            }
            tellReturned(item);
            reportDropFailure(item);
        };

        for (std::size_t slot = 0; slot < 100; ++slot)
        {
            const auto itemNumber = player->inventoryItems[slot];
            if (itemNumber == 0)
            {
                continue;
            }
            const auto *found = runtime.get_item_data(itemNumber);
            if (!found)
            {
                reportMissing("Item", itemNumber);
                player->inventoryItems[slot] = 0;
                player->inventoryUses[slot] = -1;
                continue;
            }
            auto *item = const_cast<ItemRecord *>(found);
            specialTextBlock = static_cast<std::int16_t>(get_item_ability_value(0x9b, 0, item, runtime));

            bool remove = player->livesRemaining == 1 || (player->flagsAt6F4 & 0x0001u) != 0;
            if (!remove)
            {
                if (!item_has_ability(100, 0, item, runtime) && !item_has_ability(0x53, 0, item, runtime))
                {
                    remove = true;
                }
            }
            if (!remove)
            {
                continue;
            }

            removeAndDispose(*item, itemNumber, player->inventoryUses[slot]);
            player->inventoryItems[slot] = 0;
            player->inventoryUses[slot] = -1;
        }

        for (std::size_t slot = 0; slot < 50; ++slot)
        {
            const auto itemNumber = player->keyItems[slot];
            if (itemNumber == 0)
            {
                continue;
            }
            const auto *found = runtime.get_item_data(itemNumber);
            if (!found)
            {
                reportMissing("Key", itemNumber);
            }
            else
            {
                auto *item = const_cast<ItemRecord *>(found);
                removeAndDispose(*item, itemNumber, player->keyUses[slot]);
            }
            player->keyItems[slot] = 0;
            player->keyUses[slot] = -2;
        }

        for (std::size_t slot = 0; slot < 20; ++slot)
        {
            if (player->wornItems[slot] != 0)
            {
                const auto *item = runtime.get_item_data(player->wornItems[slot]);
                runtime.suicideUnequip(user, *player, item);
            }
            player->wornItems[slot] = 0;
            player->wornItemUsesAt67C[slot] = -1;
        }
        if (player->weaponHand != 0)
        {
            const auto *item = runtime.get_item_data(player->weaponHand);
            runtime.suicideUnequip(user, *player, item);
        }
        std::memset(player->unknown628, 0, sizeof player->unknown628);
        player->weaponHand = 0;
        player->carriedItemWeight = 0;

        for (std::size_t slot = 0; slot < 10; ++slot)
        {
            if (player->activeSpells[slot] == 0)
            {
                continue;
            }
            const auto value = player->activeSpellValues[slot];
            const auto *spell = runtime.get_spell_data(player->activeSpells[slot]);
            player->activeSpells[slot] = 0;
            player->activeSpellValues[slot] = 0;
            player->activeSpellRounds[slot] = 0;
            if (spell)
            {
                runtime.suicideSpellUpkeep(user, *player, spell, value);
            }
        }
        player->spellStateAtBE = 0;

        if ((player->flagsAt6F4 & 0x0001u) != 0 || player->livesRemaining <= 1)
        {
            runtime.saveEvilPoints(user);
            player->lastEvilPointSaveDateAt7D2 = runtime.today();
            const bool includeExperience = (player->flagsAt700 & 0x0400u) != 0 && settings.preserveExperienceOnReroll;
            runtime.savePermanentInfo(user, includeExperience);
            runtime.removeReroll(user);
            if (player->gangNameAt6C8[0] != '\0')
            {
                runtime.removeFromGang(user, player->gangNameAt6C8);
            }
            runtime.stopFollowing(user, -1);
            runtime.removeUsersBankbooks(user);
            runtime.suicideDeletePlayer(user);
            runtime.suicideClearPlayer(user);
            runtime.leaveFullscreenHostMode(user);

            runtime.append("\x1b[[\x1b[1;31;40m| \b \b \b \b \b]");
            if (runtime.mudLogMode() == 1)
            {
                // TODO: native behavior. clear_player runs before this formatter,
                // so the DLL normally logs an empty character name.
                runtime.mudLog(std::string("User ") + player->name + " has rerolled.\r\n");
            }
            runtime.append("\rAfter a LONG thought, you take your own life\r");
            runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
            runtime.prfMenu(user);
            runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
            runtime.tell_user(user);
            return 1;
        }

        runtime.suicideUpdateWeight(*player, user);
        --player->livesRemaining;
        runtime.echonu(user);
        runtime.append("\x1b[[\x1b[1;31;40m| \b \b \b \b \b]");
        if (runtime.mudLogMode() == 1)
        {
            runtime.mudLog(std::string("User ") + player->name + " has committed suicide.\r\n");
        }
        runtime.append("\rAfter a LONG thought, you take your own life.\r");
        // prf("You now have %d lives remaining.\r", lives) and prf("%s took their own life!\r", name): one prf each.
        runtime.append("You now have " + std::to_string(player->livesRemaining) + " lives remaining.\r");
        runtime.tell_user(user);

        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
        runtime.append(std::string(player->name) + " took their own life!\r");
        runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);

        player->healthAtB0 = static_cast<std::int16_t>(player->maximumHitPoints);
        player->currentMana = static_cast<std::int16_t>(player->maximumMana);
        player->mapNumber = destinationMap;
        player->roomNumber = destinationRoom;
        runtime.calculateSecondaryStats(user, 2);
        if (specialTextBlock != 0)
        {
            runtime.suicideTextBlock(user, static_cast<std::uint32_t>(static_cast<std::int32_t>(specialTextBlock)));
        }
        return 0;
    }

    void CommitSuicideRuntime::suicideCleanupWhenUserLeaves(int user)
    {
        cleanup_when_user_leaves(user, *this, *this);
    }

    void CommitSuicideRuntime::suicideRemoveLogical(ItemRecord &item, PlayerRecord &player)
    {
        (void)remove_logical_from_user(&item, player.bbsName, *this, *this);
    }

    bool CommitSuicideRuntime::suicideDisposeInRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item,
                                                    std::int32_t uses, ItemDisposalState &state)
    {
        return dispose_of_item_in_room(room, map, item, uses, state, *this, *this);
    }

    bool CommitSuicideRuntime::suicideDisposeInTrail(std::uint32_t item, std::int32_t uses, const PlayerRecord &player)
    {
        return dispose_of_item_in_trail(item, uses, &player, *this, *this);
    }

    void CommitSuicideRuntime::suicideUnequip(int user, PlayerRecord &player, const ItemRecord *item)
    {
        unequip_apply_item_abilities(user, &player, item);
    }

    void CommitSuicideRuntime::suicideSpellUpkeep(int user, PlayerRecord &player, const SpellRecord *spell,
                                                  std::int32_t value)
    {
        perform_spell_termination_player_upkeep(user, &player, spell, value, false, *this);
    }

    void CommitSuicideRuntime::suicideUpdateWeight(PlayerRecord &player, int user)
    {
        update_weight_carried(player, user, *this, *this, *this, *this);
    }

    void CommitSuicideRuntime::suicideDeletePlayer(int user)
    {
        delete_player(user, *this, *this);
    }

    void CommitSuicideRuntime::suicideClearPlayer(int user)
    {
        clear_player(user, *this, *this);
    }

    void CommitSuicideRuntime::suicideTextBlock(int user, std::uint32_t block)
    {
        (void)perform_text_block_as_special_command(user, block, *this, *this);
    }

    // 00419a33. Resolve lethal player health, arena rescue, ordinary life loss,
    // item disposal and the final character deletion path.
    std::uint32_t check_kill_user(PlayerRecord *suppliedPlayer, int user, ItemDisposalState &disposalState,
                                  const KillUserSettings &settings, KillUserRuntime &runtime)
    {
        auto *player = suppliedPlayer ? suppliedPlayer : runtime.get_player(user);
        std::int16_t specialTextBlock = 0;
        if (!player || player->healthAtB0 > 0)
        {
            return 0;
        }

        std::uint32_t destinationMap = 1;
        std::uint32_t destinationRoom = player->legalScore < 40 ? settings.normalStartRoom : settings.evilStartRoom;

        runtime.stopFollowing(user, -1);
        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room)
        {
            return 0;
        }
        clear_search_flags(player, room);

        const bool arenaDeath = room->roomType == 5 && settings.arenaRescueEnabled;
        if (!arenaDeath && static_cast<std::int32_t>(player->healthAtB0) > settings.lethalHealthThreshold)
        {
            player->draggedUser = -1;
            return 0;
        }

        constexpr auto clearBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                        "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto brightWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";

        runtime.append(clearBrightRed);
        runtime.append("You have been killed!\r");
        if (runtime.mudLogMode() == 1)
        {
            runtime.mudLog(std::string("User ") + player->name + " has been killed.\r\n");
        }
        runtime.tell_user(user);

        runtime.suicideCleanupWhenUserLeaves(user);
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0002u);
        player->draggedUser = -1;
        player->lightItemSlotAt6BA = -1;
        player->lightAtCC = 0;
        player->itemEffectValueAt6B8 = 0;
        player->queuedExitAt6F6 = -1;
        player->delay = 0;

        // prf("\r%s is dead.\r", name): one prf.
        runtime.append(brightRed);
        runtime.append("\r" + std::string(player->name) + " is dead.\r");
        runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);

        for (std::size_t slot = 0; slot < 10; ++slot)
        {
            if (player->activeSpells[slot] == 0)
            {
                continue;
            }
            const auto value = player->activeSpellValues[slot];
            const auto *spell = runtime.get_spell_data(player->activeSpells[slot]);
            player->activeSpells[slot] = 0;
            player->activeSpellValues[slot] = 0;
            player->activeSpellRounds[slot] = 0;
            if (spell)
            {
                runtime.suicideSpellUpkeep(user, *player, spell, value);
            }
        }
        player->spellStateAtBE = 0;

        if (room->returnRoomOnDeathAt56C != 0)
        {
            destinationRoom = room->returnRoomOnDeathAt56C;
            destinationMap = room->mapNumber;
        }

        if (arenaDeath)
        {
            player->healthAtB0 = player->savedHitPointsAt712;
            player->currentMana = static_cast<std::int16_t>(player->maximumMana);
            player->mapNumber = destinationMap;
            player->roomNumber = destinationRoom;
            runtime.calculateSecondaryStats(user, 2);

            runtime.append(brightWhite);
            runtime.append("But, because you were in a colliseum, you have been saved.\r");
            runtime.append("You have " + std::to_string(player->livesRemaining) + " lives left.\r");
            runtime.tell_user(user);

            runtime.append("\r" + std::string(player->name) + " appeared on the floor in the middle of the room.\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
            runtime.echonu(user);
            return 1;
        }

        room->dirty = 1;
        room->runicAt534 += player->runic;
        room->platinumAt538 += player->platinum;
        room->goldAt53C += player->gold;
        room->silverAt540 += player->silver;
        room->copperAt544 += player->copper;
        // Preserve the native clearing order.
        player->copper = 0;
        player->gold = 0;
        player->silver = 0;
        player->platinum = 0;
        player->runic = 0;

        const auto reportMissing = [&](const char *kind, std::uint32_t itemNumber)
        {
            char message[96]{};
            std::snprintf(message, sizeof message, "Kil:%s %d not found", kind, static_cast<std::int32_t>(itemNumber));
            runtime.internal_error(message, user);
        };
        // prf("Your %s has returned to its rightful place.\r", name): one prf.
        const auto tellReturned = [&](const ItemRecord &item)
        {
            runtime.append("Your " + std::string(item.name) + " has returned to its rightful place.\r");
            runtime.tell_user(user);
        };
        const auto reportDropFailure = [&](const ItemRecord &item)
        {
            if (!runtime.itemDropDiagnosticsEnabled())
            {
                return;
            }
            char message[192]{};
            std::snprintf(message, sizeof message, "Failed to drop %s%s in %d/%d",
                          item.gameLimit == 0 ? "" : "limited ", item.name,
                          static_cast<std::int32_t>(player->roomNumber), static_cast<std::int32_t>(player->mapNumber));
            runtime.internal_error(message, -1);
        };
        const auto removeOwnership = [&](ItemRecord &item) { runtime.suicideRemoveLogical(item, *player); };
        const auto disposeInventoryItem = [&](ItemRecord &item, std::uint32_t itemNumber, std::int32_t uses)
        {
            removeOwnership(item);
            if (item.discardOnDisconnectAt42C != 0)
            {
                tellReturned(item);
                return;
            }
            if (runtime.suicideDisposeInRoom(player->roomNumber, player->mapNumber, itemNumber, uses, disposalState))
            {
                return;
            }
            if (runtime.suicideDisposeInTrail(itemNumber, uses, *player))
            {
                return;
            }
            if (runtime.suicideDisposeInRoom(0xa4, 1, itemNumber, uses, disposalState))
            {
                return;
            }
            tellReturned(item);
            reportDropFailure(item);
        };
        const auto disposeKey = [&](ItemRecord &item, std::uint32_t itemNumber, std::int32_t uses)
        {
            removeOwnership(item);
            if (item.discardOnDisconnectAt42C != 0)
            {
                tellReturned(item);
                return;
            }
            if (runtime.suicideDisposeInRoom(player->roomNumber, player->mapNumber, itemNumber, uses, disposalState))
            {
                return;
            }
            if (runtime.suicideDisposeInTrail(itemNumber, uses, *player))
            {
                return;
            }
            tellReturned(item);
            reportDropFailure(item);
        };

        for (std::size_t slot = 0; slot < 100; ++slot)
        {
            const auto itemNumber = player->inventoryItems[slot];
            if (itemNumber == 0)
            {
                continue;
            }
            const auto *found = runtime.get_item_data(itemNumber);
            if (!found)
            {
                reportMissing("Item", itemNumber);
                player->inventoryItems[slot] = 0;
                player->inventoryUses[slot] = -1;
                continue;
            }
            auto *item = const_cast<ItemRecord *>(found);
            specialTextBlock = static_cast<std::int16_t>(get_item_ability_value(0x9b, 0, item, runtime));

            if (player->livesRemaining != 1 &&
                (item_has_ability(100, 0, item, runtime) || item_has_ability(0x53, 0, item, runtime)))
            {
                continue;
            }

            disposeInventoryItem(*item, itemNumber, player->inventoryUses[slot]);
            player->inventoryItems[slot] = 0;
            player->inventoryUses[slot] = -1;
        }

        for (std::size_t slot = 0; slot < 50; ++slot)
        {
            const auto itemNumber = player->keyItems[slot];
            if (itemNumber == 0)
            {
                continue;
            }
            const auto *found = runtime.get_item_data(itemNumber);
            if (!found)
            {
                reportMissing("Key", itemNumber);
            }
            else
            {
                auto *item = const_cast<ItemRecord *>(found);
                disposeKey(*item, itemNumber, player->keyUses[slot]);
            }
            player->keyItems[slot] = 0;
            player->keyUses[slot] = -2;
        }

        for (std::size_t slot = 0; slot < 20; ++slot)
        {
            if (player->wornItems[slot] != 0)
            {
                const auto *item = runtime.get_item_data(player->wornItems[slot]);
                runtime.suicideUnequip(user, *player, item);
            }
            player->wornItems[slot] = 0;
            player->wornItemUsesAt67C[slot] = -1;
        }
        if (player->weaponHand != 0)
        {
            const auto *item = runtime.get_item_data(player->weaponHand);
            runtime.suicideUnequip(user, *player, item);
        }
        std::memset(player->unknown628, 0, sizeof player->unknown628);
        player->weaponHand = 0;

        --player->livesRemaining;
        if (player->livesRemaining > 0)
        {
            player->carriedItemWeight = 0;
            runtime.suicideUpdateWeight(*player, user);
            player->healthAtB0 = static_cast<std::int16_t>(player->maximumHitPoints);
            player->currentMana = static_cast<std::int16_t>(player->maximumMana);
            player->mapNumber = destinationMap;
            player->roomNumber = destinationRoom;
            runtime.calculateSecondaryStats(user, 2);

            runtime.append(brightWhite);
            runtime.append("But, due to a miracle, you have been saved.\r");
            runtime.append("You have " + std::to_string(player->livesRemaining) + " lives left.\r");
            runtime.echonu(user);
            runtime.prfPrompt(user);
            runtime.tell_user(user);

            runtime.append("\r" + std::string(player->name) + " appeared on the floor in the middle of the room.\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
            runtime.savePlayer(user);
            if (specialTextBlock != 0)
            {
                runtime.suicideTextBlock(user, static_cast<std::uint32_t>(static_cast<std::int32_t>(specialTextBlock)));
            }
            return 1;
        }

        runtime.saveEvilPoints(user);
        player->lastEvilPointSaveDateAt7D2 = runtime.today();
        const bool includeExperience = (player->flagsAt700 & 0x0400u) != 0 && settings.preserveExperienceOnReroll;
        runtime.savePermanentInfo(user, includeExperience);
        if (player->gangNameAt6C8[0] != '\0')
        {
            runtime.removeFromGang(user, player->gangNameAt6C8);
        }
        runtime.removeUsersBankbooks(user);
        runtime.suicideDeletePlayer(user);
        runtime.suicideClearPlayer(user);
        runtime.leaveFullscreenHostMode(user);

        runtime.append(brightRed);
        runtime.append("\rYou have no lives remaining!\r");
        runtime.append(brightWhite);
        runtime.prfMenu(user);
        runtime.append(brightWhite);
        runtime.tell_user(user);
        runtime.setHostSubstate(user, 0x38);
        runtime.resetMessageBank();
        return 1;
    }

} // namespace wccmmud
