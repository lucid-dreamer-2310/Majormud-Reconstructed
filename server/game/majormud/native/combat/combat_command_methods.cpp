#include "combat_command_methods.hpp"
#include "direction_aliases.hpp"

#include <array>
#include <string>

namespace wccmmud
{

    // 0042bb43. One roll selects both globals; the endpoint behavior remains with
    // the imported RNG adapter used elsewhere in the reconstruction.
    void select_random_attack_profile(RandomAttackProfile &profile, RandomSource &random)
    {
        const auto roll = random.genrdn(0, 100);
        if (roll < 10)
        {
            profile = {9, 75};
        }
        else if (roll < 30)
        {
            profile = {10, 100};
        }
        else if (roll < 40)
        {
            profile = {11, 100};
        }
        else if (roll < 50)
        {
            profile = {12, 100};
        }
        else if (roll < 60)
        {
            profile = {13, 110};
        }
        else if (roll < 70)
        {
            profile = {14, 110};
        }
        else if (roll < 80)
        {
            profile = {15, 115};
        }
        else if (roll < 90)
        {
            profile = {16, 120};
        }
        else
        {
            profile = {17, 125};
        }
    }

    // 0042bc34. Attack types 0..17 use the damage-bearing templates. Types above
    // 17 leave the shared strings untouched.
    void select_damage_attack_messages(std::uint32_t attackType, AttackMessageTemplates &messages)
    {
        if (attackType > 17)
        {
            return;
        }
        messages.attacker = "You %s %s for %d damage!\r";
        messages.defender = "%s %s you for %d damage!\r";
        messages.room = "%s %s %s for %s damage!\r";
    }

    // 0042bcb8.
    void select_plain_attack_messages(AttackMessageTemplates &messages)
    {
        messages.attacker = "You %s %s!\r";
        messages.defender = "%s %s you!\r";
        messages.room = "%s %s %s!\r";
    }

    // 0042bcef.
    void select_dodged_attack_messages(AttackMessageTemplates &messages)
    {
        messages.attacker = "You %s %s who dodges your attack!\r";
        messages.defender = "%s %s at you with %s %s, but you dodge the attack!\r";
        messages.room = "%s %s at %s with %s %s, but %s dodges!\r";
    }

    // 00451090. Shared target selection and protected-room handling for the attack
    // wrappers. The extra target pointer passed by several native callers is not a
    // declared argument here because this DLL body reads margv instead.
    std::uint32_t cmd_any_attack(PlayerRecord *player, AttackCommandState &attackState, AutocombatState &autocombat,
                                 MultipleOptions &options, std::uint8_t combatRoomPolicy, AnyAttackRuntime &runtime)
    {
        // Dispatch through the host adapter. A qualified call bypasses virtual
        // dispatch and refers to the pure base method, which has no definition.
        if (runtime.diagnosticMode(runtime.currentUser()) != 0)
        {
            runtime.append("\x1b[[\x1b[1;31;40m| \b \b \b \b \b]");
            runtime.append("Entering cmd_any_attack!\r");
            runtime.tell_user(runtime.currentUser());
        }
        if (!player)
        {
            return 0;
        }

        runtime.update_dynamic_stats(player);
        const auto clearSharedFlags = [&]
        {
            player->flagsAt6F4 &= 0xffbfu;
            player->flagsAt6F4 &= 0xfbffu;
            player->flagsAt7C8 &= 0xfeffu;
        };
        const auto clearAttackActivity = [&]
        {
            clearSharedFlags();
            if (attackState.attackTypeAt4877E4 != 4)
            {
                player->movementBlockAt5F6 = 0;
                player->flagsAt6F4 &= 0xfffbu;
            }
        };
        if ((player->flagsAt7C8 & 0x0080u) != 0)
        {
            clearSharedFlags();
            runtime.append("You are too afraid!\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        if (runtime.argumentCount() < 2)
        {
            clearAttackActivity();
            if (runtime.inAutocombat(runtime.currentUser(), autocombat))
            {
                runtime.display_autocombat_broken(runtime.currentUser(), false);
            }
            runtime.stopAutocombat(runtime.currentUser(), true, autocombat);

            // AttackCommandState and AutocombatState model the same two native
            // globals for different recovered subsystems; synchronize at the call.
            autocombat.attackTypeAtE0 = attackState.attackTypeAt4877E0;
            autocombat.attackTypeAtE4 = attackState.attackTypeAt4877E4;
            const bool restarted = runtime.resumeAutocombat(runtime.currentUser(), 0, autocombat);
            attackState.attackTypeAt4877E0 = autocombat.attackTypeAtE0;
            attackState.attackTypeAt4877E4 = autocombat.attackTypeAtE4;
            if (!restarted && runtime.diagnosticMode(runtime.currentUser()) != 0)
            {
                runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
                runtime.append("DEBUG : COULD NOT RESTART AUTOCOMBAT.\r");
                runtime.tell_user(runtime.currentUser());
            }
            return 1;
        }

        runtime.rstrin();
        runtime.encumbrance(*player);
        std::int32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        std::int32_t ordinal = 0;
        const auto target = runtime.findActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1),
                                                     targetType, auxiliary, ordinal, 0x883);
        if ((targetType & 0x20) != 0)
        {
            terminate_multiple_matches(0, options, runtime);
            return 1;
        }
        terminate_multiple_matches(1, options, runtime);
        if (targetType == 0)
        {
            return 0;
        }
        if (targetType != 1 && targetType != 2)
        {
            return 0;
        }

        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room)
        {
            return 1;
        }
        clearAttackActivity();

        if (targetType == 1 && target == static_cast<std::uint32_t>(runtime.currentUser()) &&
            runtime.diagnosticMode(runtime.currentUser()) == 0)
        {
            runtime.append("\x1b[[\x1b[1;31;40m| \b \b \b \b \b]");
            runtime.append("You cannot attack yourself!\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        const bool protectedRoom = combatRoomPolicy != 2 && (room->flagsAt564 & 0x01u) != 0 &&
                                   runtime.diagnosticMode(runtime.currentUser()) == 0;
        if (protectedRoom)
        {
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
            if (!runtime.displayProtectedReason(*player))
            {
                runtime.append("You are overcome with a feeling of guilt and break off your attack.\r");
                runtime.tell_user(runtime.currentUser());
            }
            return 1;
        }

        // 004512a0: the DLL checks this saved PvP relationship and reads the
        // current attack type before clearing the queue. Its local dispatch flag
        // is already 1; the conditional assignment also writes 1.
        bool announcePlayerAttack = true;
        if (targetType == 1 && runtime.combattingUser(runtime.currentUser(), static_cast<int>(target), autocombat) &&
            runtime.currentAttackType(runtime.currentUser(), autocombat) != 4)
        {
            announcePlayerAttack = true;
        }

        if (runtime.inAutocombat(runtime.currentUser(), autocombat))
        {
            runtime.display_autocombat_broken(runtime.currentUser(), false);
        }
        runtime.stopAutocombat(runtime.currentUser(), true, autocombat);
        if (targetType == 1)
        {
            auto *targetPlayer = runtime.get_player(static_cast<int>(target));
            if (!targetPlayer)
            {
                return 0;
            }
            if (targetPlayer->movementBlockAt5F6 != 0 && (player->flagsAt6F4 & 0x2000u) == 0)
            {
                return 0;
            }
            targetPlayer->flagsAt6F4 &= 0xfbffu;
            targetPlayer->flagsAt7C8 &= 0xfeffu;
            runtime.attack_user_user(runtime.currentUser(), static_cast<int>(target), announcePlayerAttack);
        }
        else
        {
            runtime.attack_user_monster(runtime.currentUser(), target);
        }
        return 1;
    }

    // 004514f1. An ordinary attack defaults to type 5. An unarmed player with the
    // punch ability selects punch (1) or the constrained fallback (4).
    std::uint32_t cmd_attack(PlayerRecord *player, const char *target, AttackCommandState &state,
                             AttackCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        state.setBoth(5);
        if (player->weaponHand == 0 && runtime.userHasAbility(29, -1, player))
        {
            state.setBoth(player->movementBlockAt5F6 == 0 && (player->flagsAt6F4 & 0x0004U) == 0 ? 1 : 4);
        }
        return runtime.cmdAnyAttack(*player, target);
    }

    // 00451dad.
    std::uint32_t cmd_jumpkick(PlayerRecord *player, const char *target, AttackCommandState &state,
                               AttackCommandRuntime &runtime)
    {
        if (!player || !runtime.userHasAbility(35, -1, player))
        {
            return 0;
        }
        state.setBoth(3);
        return runtime.cmdAnyAttack(*player, target);
    }

    // 00451df2.
    std::uint32_t cmd_kick(PlayerRecord *player, const char *target, AttackCommandState &state,
                           AttackCommandRuntime &runtime)
    {
        if (!player || !runtime.userHasAbility(30, -1, player))
        {
            return 0;
        }
        state.setBoth(2);
        return runtime.cmdAnyAttack(*player, target);
    }

    // 00451e37. A readied weapon forces the punch type even when movement state
    // would otherwise select the constrained fallback.
    std::uint32_t cmd_punch(PlayerRecord *player, const char *target, AttackCommandState &state,
                            AttackCommandRuntime &runtime)
    {
        if (!player || !runtime.userHasAbility(29, -1, player))
        {
            return 0;
        }
        const bool unrestricted = player->movementBlockAt5F6 == 0 && (player->flagsAt6F4 & 0x0004U) == 0;
        state.setBoth(unrestricted || player->weaponHand != 0 ? 1 : 4);
        return runtime.cmdAnyAttack(*player, target);
    }

    // 0045156f. Constrained movement or lost stealth changes a backstab into an
    // ordinary constrained attack. With a weapon, ability 116 selects the true
    // backstab type; a missing weapon record retains the native initialized result.
    std::uint32_t cmd_backstab(PlayerRecord *player, const char *target, AttackCommandState &state, ItemRecords &items,
                               BackstabCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        if (player->movementBlockAt5F6 == 0 && (player->flagsAt6F4 & 0x0004u) == 0)
        {
            state.setBoth(5);
            return runtime.cmdAnyAttack(*player, target);
        }
        if (player->weaponHand == 0)
        {
            state.setBoth(4);
            return runtime.cmdAnyAttack(*player, target);
        }
        const auto *weapon = items.get_item_data(player->weaponHand);
        if (!weapon)
        {
            return 1;
        }
        if (!item_has_ability(0x74, 0, weapon, items))
        {
            runtime.append("You cannot backstab with this weapon.\r");
            runtime.tell_user(runtime.currentUser());
            state.attackTypeAt4877E0 = 4;
            state.attackTypeAt4877E4 = 5;
        }
        else
        {
            state.setBoth(4);
        }
        return runtime.cmdAnyAttack(*player, target);
    }

    // 0045167a: failure to know ability 32 still returns the initialized value 1.
    std::uint32_t cmd_smash(PlayerRecord *player, const char *target, AttackCommandState &state,
                            SmashCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        if (runtime.userHasAbility(32, runtime.currentUser(), nullptr))
        {
            state.setBoth(7);
            return runtime.cmdAnyAttack(*player, target);
        }
        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                       "\x1b[[\x1b[1m| \b \b \b]"
                       "\x1b[[\x1b[31m| \b \b \b]");
        runtime.append("You don't know the first thing about smashing!\r");
        runtime.tell_user(runtime.currentUser());
        return 1;
    }

    // 004516f1. A direction names a door or gate to bash; other input is passed
    // through to the ordinary attack path with attack type 6.
    std::uint32_t cmd_bash(PlayerRecord *player, const char *attackTarget, AttackCommandState &state,
                           ExitUpdateQueue &updates, BashCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        player->flagsAt6F4 &= 0xfbffu;
        player->flagsAt7C8 &= 0xfeffu;
        if (runtime.argumentCount() == 1)
        {
            runtime.killAutocombat(user, true);
            runtime.restartAutocombat(user, 0);
            return 1;
        }

        const auto attackFallback = [&](bool existingNonBashableExit) -> std::uint32_t
        {
            const int lookupUser = existingNonBashableExit ? user : -1;
            PlayerRecord *lookupPlayer = existingNonBashableExit ? nullptr : player;
            if (!runtime.userHasAbility(31, lookupUser, lookupPlayer))
            {
                runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                               "\x1b[[\x1b[1;31m| \b \b \b \b]");
                runtime.append("You don't know the first thing about bashing!\r");
                runtime.tell_user(user);
                return 1;
            }
            if (player->weaponHand == 0)
            {
                runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                               "\x1b[[\x1b[1;31m| \b \b \b \b]");
                runtime.append("You need a weapon to bash with!\r");
                runtime.tell_user(user);
                return 1;
            }
            state.setBoth(6);
            return runtime.cmdAnyAttack(*player, attackTarget);
        };

        std::int32_t parsedDirection = -1;
        if (!runtime.parseCommand(parsedDirection, runtime.argument(1)) || parsedDirection < 0 || parsedDirection >= 10)
        {
            return attackFallback(false);
        }
        const auto direction = static_cast<std::size_t>(parsedDirection);
        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->exitRooms[direction] == 0)
        {
            return attackFallback(false);
        }

        player->flagsAt6F4 &= 0xfffbu;
        player->movementBlockAt5F6 = 0;
        const auto chance = static_cast<std::int32_t>(player->effectiveStrength) +
                            static_cast<std::int16_t>(room->exitStates[direction]);
        if (runtime.isInsideAutocombat(user))
        {
            runtime.displayAutocombatBroken(user, false);
        }
        runtime.killAutocombat(user, true);

        const auto exitType = room->exitTypes[direction];
        if (exitType != 7 && exitType != 11)
        {
            return attackFallback(true);
        }
        const std::string kind = exitType == 7 ? "door" : "gate";
        if (room->exitParameters[direction] == 0)
        {
            runtime.append("The " + kind + " is already open.\r");
        }
        else
        {
            runtime.addDelay(user, 2);
            const bool opened = runtime.genrdn(0, 100) < chance;
            const auto map = player->mapNumber;
            const auto currentRoom = player->roomNumber;
            const std::string playerName = player->name;
            if (opened)
            {
                fling_open_exit(*room, direction, user, runtime, updates, runtime, runtime);
            }

            // fling_open_exit may fetch and evict a cached room record. Everything
            // needed for the local announcement was copied before that call.
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
            std::string roomMessage =
                "You see " + playerName + (opened ? " bash the " : " attempt to bash the ") + kind;
            if (direction == 8)
            {
                roomMessage += " above you.\r";
            }
            else if (direction == 9)
            {
                roomMessage += " below you.\r";
            }
            else
            {
                roomMessage += std::string(" to the ") + direction_name(direction) + ".\r";
            }
            runtime.append(roomMessage);
            runtime.tell_room(map, currentRoom, user, -1, 0, 1, 1, 0xff);
            if (opened)
            {
                runtime.append("You bashed the " + kind + " open.\r");
            }
            else
            {
                runtime.append("Your attempts to bash through fail!\r");
            }
        }

        if (runtime.genrdn(0, 100) < 25)
        {
            const auto damage = runtime.genrdn(1, 4);
            player->healthAtB0 = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->healthAtB0) -
                                                           static_cast<std::uint16_t>(damage));
            runtime.append("You take " + std::to_string(damage) + " damage for bashing the door!\r");
        }
        runtime.tell_user(user);
        return 1;
    }

    // 0046973f.
    bool cmd_appraise(PlayerRecord *player, RoomRecords &rooms, AppraiseRuntime &runtime)
    {
        if (!player || runtime.argumentCount() < 2)
        {
            return false;
        }
        auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->shopIdAt440 == 0)
        {
            return false;
        }
        runtime.rstrin();
        runtime.sellItem(room->shopIdAt440, runtime.argument(1), true);
        return true;
    }

} // namespace wccmmud
