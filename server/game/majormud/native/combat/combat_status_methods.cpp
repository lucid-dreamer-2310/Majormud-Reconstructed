#include "combat_status_methods.hpp"
#include "character_methods.hpp"
#include "player_methods.hpp"
#include "support_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {
        constexpr auto combatHeader = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                      "\x1b[[\x1b[0;33m| \b \b \b \b]";
    }

    // 00420cb2.
    bool check_confusion(int user, PlayerRecord *player, DynamicPlayerStats &dynamic, UserAbilities &abilities,
                         MessageCache &messages, PlayerRecords &players, ConfusionRuntime &runtime,
                         RandomSource &random)
    {
        if (!player || (player->flagsAt6F4 & 0x0080u) == 0)
        {
            return false;
        }
        dynamic.update_dynamic_stats(player);
        std::int32_t messageNumber = 0;
        const auto chance = abilities.get_user_ability_value(0x47, -1, player, 0x65, &messageNumber);
        if (chance <= 0 || random.genrdn(0, 100) >= chance)
        {
            return false;
        }

        const auto *message =
            messageNumber == 0 ? nullptr : messages.get_message_data(static_cast<std::uint32_t>(messageNumber));
        if (message)
        {
            runtime.append(message_line(*message, 1));
            runtime.append("\r");
            runtime.tell_user(user);
            runtime.appendNameFormat(message_line(*message, 2), player->name);
            runtime.append("\r");
        }
        else
        {
            runtime.append("You look around stupidly and do nothing!\r");
            runtime.tell_user(user);
            runtime.append(player->name);
            runtime.append(" looks around stupidly and foams at the mouth!\r");
        }
        runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
        add_delay(user, 1, players, runtime);
        return true;
    }

    // 0044bd6e.
    void display_autocombat_broken(int user, bool announceToRoom, PlayerRecords &players,
                                   AutocombatDisplayRuntime &runtime)
    {
        if (user < 0 || user > runtime.maximumTerminalNumber())
        {
            return;
        }
        runtime.append(combatHeader);
        runtime.updateTopList(user);
        runtime.append("*Combat Off*\r");
        runtime.prf_prompt(user);
        runtime.tell_user(user);
        if (!announceToRoom)
        {
            return;
        }

        runtime.append(combatHeader);
        runtime.appendNameFormat("%s breaks off combat.\r", get_player_name(user, players));
        // Native 00416AC7 then 00416C31 perform independent lookups in this order.
        const auto room = get_player_room(user, players);
        const auto map = get_player_map(user, players);
        runtime.tell_room(map, room, user, -1, 0, 1, 1, 0xff);
    }

    // 0044c096.
    void validate_auto_combat(int user, AutocombatState &state, PlayerRecords &players, MonsterRecords &monsters,
                              AutocombatDisplayRuntime &runtime)
    {
        if (!is_inside_autocombat(user, state) || user < 0 || static_cast<std::size_t>(user) >= state.users.size())
        {
            return;
        }
        auto *player = players.get_player(user);
        const auto &combat = state.users[static_cast<std::size_t>(user)];
        if (combat.targetUser == -1)
        {
            if (combat.targetMonster == 0xffff)
            {
                return;
            }
            const auto *monster = monsters.get_monster_data(combat.targetMonster);
            // Native 0044C12C goes straight to cleanup on a missing monster,
            // even if get_player(user) returned null. With a present monster,
            // the original dereferences the actor before checking its pointer.
            if (!monster || monster->roomNumber != player->roomNumber || monster->mapNumber != player->mapNumber)
            {
                kill_autocombat(user, true, state, players);
                display_autocombat_broken(user, false, players, runtime);
            }
            return;
        }

        // Native 00416ac7/00416c31 room and map accessors each perform a
        // separate player lookup; the map lookup is skipped on a room mismatch.
        if (get_player_room(combat.targetUser, players) == player->roomNumber &&
            get_player_map(combat.targetUser, players) == player->mapNumber)
        {
            player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0200u);
        }
        else if ((player->flagsAt6F4 & 0x0200u) == 0)
        {
            player->flagsAt6F4 |= 0x0200u;
            player->autocombatRoomChangeAt723 = 0;
        }
    }

} // namespace wccmmud
