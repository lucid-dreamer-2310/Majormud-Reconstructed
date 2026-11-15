#include "look_command.hpp"
#include "direction_aliases.hpp"

#include <stdexcept>
#include <string>

namespace wccmmud
{
    namespace
    {
        constexpr int opposite[]{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto errorColour = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto magenta = "\x1b[[\x1b[0;35m| \b \b \b \b]";
        constexpr auto cyan = "\x1b[[\x1b[0;36m| \b \b \b \b]";

        int signedUser(std::uint32_t bits)
        {
            return bits <= 0x7fffffffU ? static_cast<int>(bits) : -1 - static_cast<int>(0xffffffffU - bits);
        }
    } // namespace

    bool LookCommandRuntime::lookCanSee(int user, const PlayerRecord &player, LookCommandServices &s)
    {
        std::int32_t light;
        std::string_view lightDescription;
        return can_see(user, &player, &light, &lightDescription, s.players, s.rooms, s.sessions, s.abilities, *this);
    }

    bool LookCommandRuntime::lookInAutocombat(int user, const LookCommandServices &s)
    {
        return is_inside_autocombat(user, s.combat);
    }

    std::int32_t LookCommandRuntime::lookMatchCombatTarget(int user, const char *query, std::int32_t &targetType,
                                                           LookCommandServices &s)
    {
        return match_combat_target(user, query, &targetType, s.combat, s.players, s.monsters, s.text);
    }

    std::uint8_t LookCommandRuntime::lookSpecialCommand(int user, std::uint32_t block, LookCommandServices &s)
    {
        return perform_special_command(user, block, s.blocks, s.input, s.actions, s.specialCommandTrace);
    }

    int LookCommandRuntime::lookNameMatches(const char *query, const char *name, LookCommandServices &s)
    {
        return h_ljnsame(query, name, s.text);
    }

    const MessageRecord *LookCommandRuntime::lookMessage(std::uint32_t number, LookCommandServices &s)
    {
        return s.messages.get_message_data(number);
    }

    // 00451ea8. Returns handled/not handled. This body does not own its player;
    // callbacks can observe the temporary room change during a directional peek.
    bool cmd_look(PlayerRecord *player, LookCommandServices &s)
    {
        if (!player)
        {
            return false;
        }
        auto &r = s.runtime;
        if (!r.lookCanSee(r.currentUser(), *player, s))
        {
            return true;
        }
        const auto broadcast = [&](int excludeOther = -1)
        { r.tell_room(player->mapNumber, player->roomNumber, r.currentUser(), excludeOther, 0, 1, 1, 0xff); };
        const auto notHere = [&]()
        {
            r.append(errorColour);
            r.rstrin();
            r.append(std::string("You do not see ") + r.argument(1) + " here!\r");
            r.tell_user(r.currentUser());
        };
        if (r.argumentCount() == 1)
        {
            r.display_room_desc(r.currentUser(), 1, 0, -1, 0);
            if (player->movementBlockAt5F6 == 0)
            {
                r.append(clearLine);
                r.append(std::string(player->name) + " is looking around the room.\r");
                broadcast();
            }
            return true;
        }
        if (r.argumentCount() < 2)
        {
            return false;
        }

        std::int32_t direction;
        const auto parsed = r.parse_command(direction, r.argument(1));
        if (parsed != 0 && direction < 10)
        {
            // The DLL has no lower-bound check and would index before its arrays.
            if (direction < 0)
            {
                throw std::out_of_range("Negative LOOK direction from parser");
            }
            const auto originalRoom = get_player_room(r.currentUser(), s.players);
            const auto *room = s.rooms.get_room_data(originalRoom, player->mapNumber);
            const auto noExit = [&]()
            {
                r.append(errorColour);
                if (direction == 8)
                {
                    r.append("There are no exits upwards!\r");
                }
                else if (direction == 9)
                {
                    r.append("There are no exits downwards!\r");
                }
                else
                {
                    r.append(std::string("There are no exits to the ") + direction_name(direction) + "!\r");
                }
                r.tell_user(r.currentUser());
            };
            const auto closed = [&]()
            {
                r.append("The door is closed in that direction!\r");
                r.tell_user(r.currentUser());
            };
            if (!room || room->exitRooms[direction] == 0)
            {
                noExit();
                return true;
            }
            auto destinationMap = player->mapNumber;
            switch (room->exitTypes[direction])
            {
            case 2:
                if (room->exitStates[direction] != 0)
                {
                    closed();
                    return true;
                }
                break;
            case 6:
                // Assembly tests the same bit twice. With ordinary record reads
                // this reduces to one test, preserving its effective condition.
                if ((room->exitParameters[direction] & 8) == 0)
                {
                    noExit();
                    return true;
                }
                break;
            case 7:
                if (room->exitParameters[direction] != 0)
                {
                    closed();
                    return true;
                }
                break;
            case 8:
                destinationMap = room->exitParameters[direction]; // lost in Ghidra
                break;
            case 9:
                if (room->exitStates[direction] == 2)
                {
                    noExit();
                    return true;
                }
                break;
            case 10:
            case 12:
                noExit();
                return true;
            case 22:
                if (room->exitMessages[direction] != 0)
                {
                    if (const auto *message = r.lookMessage(room->exitMessages[direction], s))
                    {
                        r.append(std::string(message_line(*message, 1)) + '\r');
                        r.tell_user(r.currentUser());
                    }
                    return true;
                }
                break;
            }
            const auto originalMap = player->mapNumber;
            if (player->movementBlockAt5F6 == 0)
            {
                r.append(clearLine);
                if (direction == 8)
                {
                    r.append(std::string(player->name) + " is looking up.\r");
                }
                else if (direction == 9)
                {
                    r.append(std::string(player->name) + " is looking down.\r");
                }
                else
                {
                    r.append(std::string(player->name) + " is looking to the " + direction_name(direction) + ".\r");
                }
                broadcast();
            }
            set_player_room(r.currentUser(), room->exitRooms[direction], destinationMap, 1, s.players, s.rooms,
                            s.roomChanges, r);
            // It passes the SOURCE room's type and ignores the policy result.
            r.user_allowed_in_room(r.currentUser(), player->roomNumber, player->mapNumber, room->roomType, 1);
            r.display_room_desc(r.currentUser(), 1, 1, -1, 1);
            if (player->movementBlockAt5F6 == 0)
            {
                r.append(std::string(clearLine) + magenta);
                const auto from = opposite[direction];
                if (from == 8)
                {
                    r.append(std::string(player->name) + " peeks in from above!\r");
                }
                else if (from == 9)
                {
                    r.append(std::string(player->name) + " peeks in from below!\r");
                }
                else
                {
                    r.append(std::string(player->name) + " peeks in from the " + direction_name(from) + "!\r");
                }
                broadcast();
            }
            set_player_room(r.currentUser(), originalRoom, originalMap, 1, s.players, s.rooms, s.roomChanges, r);
            return true;
        }

        r.rstrin();
        std::int32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        std::int32_t ordinal = 0;
        auto target = r.find_action_target(player->roomNumber, player->mapNumber, r.argument(1), targetType, auxiliary,
                                           ordinal, 0xf037);
        if ((targetType & 0x20) != 0)
        {
            if (!r.lookInAutocombat(r.currentUser(), s))
            {
                terminate_multiple_matches(0, s.multipleOptions, r);
                return true;
            }
            target = static_cast<std::uint32_t>(r.lookMatchCombatTarget(r.currentUser(), r.argument(1), targetType, s));
            if (targetType == 0)
            {
                terminate_multiple_matches(0, s.multipleOptions, r);
                return true;
            }
        }
        terminate_multiple_matches(1, s.multipleOptions, r);
        if (targetType == 0)
        {
            if (r.display_item_in_shop(r.currentUser(), r.argument(1)))
            {
                return true;
            }
            if (r.display_coin_description(r.currentUser(), r.argument(1)))
            {
                return true;
            }
            const auto *room = s.rooms.get_room_data(player->roomNumber, player->mapNumber);
            if (room && room->specialCommandText != 0 &&
                r.lookSpecialCommand(r.currentUser(), room->specialCommandText, s) != 0)
            {
                r.prf_prompt(r.currentUser());
                r.tell_user(r.currentUser());
                return true;
            }
            if (r.lookNameMatches(r.argument(1), player->name, s) != 0)
            {
                r.display_user_desc(r.currentUser());
            }
            else
            {
                notHere();
            }
            return true;
        }
        if (targetType == 1)
        {
            const auto *other = s.players.get_player(signedUser(target));
            if (!other || (static_cast<std::uint32_t>(r.currentUser()) != target && other->movementBlockAt5F6 != 0 &&
                           (player->flagsAt6F4 & 0x2000) == 0))
            {
                notHere();
                return true;
            }
            r.display_user_desc(signedUser(target));
            if (other->movementBlockAt5F6 == 0 && player->movementBlockAt5F6 == 0)
            {
                r.append(clearLine);
                r.append(cyan);
                r.append(std::string(player->name) + " looks " + other->name + " up and down.\r");
                broadcast(signedUser(target));
            }
            if (player->movementBlockAt5F6 == 0 && static_cast<std::uint32_t>(r.currentUser()) != target)
            {
                r.append(std::string(clearLine) + cyan);
                r.append(std::string(player->name) + " is looking at you.\r");
                r.prf_prompt(signedUser(target));
                r.tell_user(signedUser(target));
            }
            return true;
        }
        switch (targetType)
        {
        case 2:
            r.display_monster_desc(target);
            break;
        case 8:
        case 4:
            r.display_item_desc(target);
            break;
        case 16:
            display_spell_desc(target, s.spells, r);
            break;
        default:
            r.append(errorColour);
            r.append("Why would you want to look at that?\r");
            r.tell_user(r.currentUser());
        }
        return true;
    }

} // namespace wccmmud
