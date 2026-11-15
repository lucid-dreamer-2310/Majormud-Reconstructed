#include "user_movement_methods.hpp"
#include "direction_aliases.hpp"

#include "addon_methods.hpp"
#include "economy_methods.hpp"
#include "player_methods.hpp"
#include "support_methods.hpp"
#include "utility_methods.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        constexpr std::array<std::uint32_t, 10> kOppositeDirection{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};

        constexpr std::string_view kClearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view kNormalWhite = "\x1b[[\x1b[0;37m| \b \b \b \b]";
        constexpr std::string_view kBrightWhite = "\x1b[[\x1b[1;37m| \b \b \b \b]";
        constexpr std::string_view kBrightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr std::string_view kBrightYellow = "\x1b[[\x1b[1;33m| \b \b \b \b]";
        constexpr std::string_view kGreen = "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr std::string_view kRed = "\x1b[[\x1b[31m| \b \b \b]";
        constexpr std::string_view kYellow = "\x1b[[\x1b[0;33m| \b \b \b \b]";
        constexpr std::string_view kWhiteOnBlack = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr std::string_view kClearNormalWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                       "\x1b[[\x1b[0;37m| \b \b \b \b]";
        constexpr std::string_view kClearBrightWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                       "\x1b[[\x1b[1;37m| \b \b \b \b]";
        constexpr std::string_view kClearBrightYellow = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                        "\x1b[[\x1b[1;33m| \b \b \b \b]";
        constexpr std::string_view kClearGreen = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                 "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr std::string_view kBackspaceJoin = " \b";

        template <typename... Args> std::string formatNative(std::string_view format, Args... args)
        {
            const std::string owned(format);
            const int length = std::snprintf(nullptr, 0, owned.c_str(), args...);
            if (length <= 0)
            {
                return {};
            }
            std::string result(static_cast<std::size_t>(length), '\0');
            std::snprintf(result.data(), result.size() + 1, owned.c_str(), args...);
            return result;
        }

        // prf(prefix); prf("%s\r", text): the text and its line end are one prf in the DLL.
        void appendLine(MoveUserRuntime &runtime, std::string_view prefix, std::string_view text)
        {
            runtime.append(prefix);
            runtime.append(std::string(text) + "\r");
        }

        void tellLine(int user, MoveUserRuntime &runtime, std::string_view prefix, std::string_view text)
        {
            runtime.append(prefix);
            runtime.append(text);
            runtime.tell_user(user);
        }

        std::string greenPlayerName(const char *name)
        {
            return formatNative("%s%s", kGreen.data(), name);
        }

        std::string yellowGreenPlayerName(const char *name)
        {
            return formatNative("%s%s%s", kBrightYellow.data(), name, kGreen.data());
        }

        void displayMovedRoom(int user, std::uint32_t direction, MoveUserRuntime &runtime)
        {
            runtime.displayRoomDescription(user, get_room_description_mode(user, runtime), 0,
                                           static_cast<int>(kOppositeDirection[direction]));
        }

        // One room line of a movement message, in the DLL's order: the prefix prf (none when empty), then the first
        // argument is built (a player-name lookup for the exits that use it), the text and its line end, and the room
        // is looked up last, just before tell_room.
        void broadcastMessageLine(MoveUserRuntime &runtime, const MessageRecord &message, unsigned line,
                                  std::string_view prefix, std::uint32_t map,
                                  const std::function<std::uint32_t()> &roomOf, int user, int excludedUser,
                                  const std::function<std::string()> &firstArgumentOf,
                                  const char *secondArgument = nullptr, bool doubleCarriageReturn = false)
        {
            const auto text = message_line(message, line);
            if (text.empty())
            {
                return;
            }
            if (!prefix.empty())
            {
                runtime.append(prefix);
            }
            const auto firstArgument = firstArgumentOf();
            if (secondArgument)
            {
                runtime.append(formatNative(text, firstArgument.c_str(), secondArgument));
            }
            else
            {
                runtime.append(formatNative(text, firstArgument.c_str()));
            }
            runtime.append(doubleCarriageReturn ? "\r\r" : "\r");
            runtime.tell_room(map, roomOf(), user, excludedUser, 0, 1, 1, 0xff);
        }

        std::function<std::uint32_t()> fixedRoom(std::uint32_t room)
        {
            return [room] { return room; };
        }

        std::function<std::string()> fixedText(std::string text)
        {
            return [text] { return text; };
        }

        void tellDraggingUser(int mover, std::uint32_t direction, MovementModeState &movement, MoveUserRuntime &runtime,
                              bool includePrompt)
        {
            runtime.append(kBrightRed);
            runtime.append(formatNative("%s is dragging you around.\r", get_player_name(mover, runtime)));
            runtime.tell_user(movement.draggingUser);
            displayMovedRoom(movement.draggingUser, direction, runtime);
            if (includePrompt)
            {
                runtime.prfPrompt(movement.draggingUser);
                runtime.tell_user(movement.draggingUser);
            }
        }

        void appendNormalDeparture(std::uint32_t direction, std::string_view dragSuffix, RandomSource &random,
                                   BufferedGameOutput &output)
        {
            if (direction == 8)
            {
                output.append(formatNative(" just left up%swards%s.", kBackspaceJoin.data(), dragSuffix.data()));
                return;
            }
            if (direction == 9)
            {
                output.append(formatNative(" just left down%swards%s.", kBackspaceJoin.data(), dragSuffix.data()));
                return;
            }
            const auto grammar = random.genrdn(1, 4);
            if (grammar == 2)
            {
                output.append(formatNative(" just left to %sthe %s%s.", kBackspaceJoin.data(),
                                           direction_name(direction, 1), dragSuffix.data()));
            }
            else if (grammar == 3)
            {
                output.append(formatNative(" just left to th%se %s%s.", kBackspaceJoin.data(),
                                           direction_name(direction, 2), dragSuffix.data()));
            }
            else
            {
                output.append(formatNative(" just left to t%she %s%s.", kBackspaceJoin.data(),
                                           direction_name(direction), dragSuffix.data()));
            }
        }

        void appendNormalArrival(std::uint32_t direction, std::string_view dragSuffix, BufferedGameOutput &output)
        {
            const auto opposite = kOppositeDirection[direction];
            if (opposite == 8)
            {
                output.append(formatNative(" walks into the room from above%s.", dragSuffix.data()));
            }
            else if (opposite == 9)
            {
                output.append(formatNative(" walks into the room from below%s.", dragSuffix.data()));
            }
            else
            {
                output.append(
                    formatNative(" walks into the room from the %s%s.", direction_name(opposite), dragSuffix.data()));
            }
        }

        void broadcastOrdinaryMovement(int user, const PlayerRecord &player, std::uint32_t sourceMap,
                                       std::uint32_t sourceRoom, std::uint32_t destinationMap, std::uint32_t direction,
                                       std::string_view dragSuffix, MovementModeState &movement,
                                       MoveUserRuntime &runtime)
        {
            runtime.append(kClearLine);
            runtime.tell_room(sourceMap, sourceRoom, user, movement.draggingUser, 0, 1, 0, 0xff);
            runtime.append(player.name);
            runtime.tell_room(sourceMap, sourceRoom, user, movement.draggingUser, 0, 1, 0, 9);
            appendNormalDeparture(direction, dragSuffix, runtime, runtime);
            runtime.tell_room(sourceMap, sourceRoom, user, movement.draggingUser, 0, 1, 0, 0x0b);
            runtime.append("\r");
            runtime.tell_room(sourceMap, sourceRoom, user, movement.draggingUser, 0, 1, 1, 0x0a);
            runtime.clrprf();

            runtime.append(kClearLine);
            runtime.tell_room(destinationMap, get_player_room(user, runtime), user, movement.draggingUser, 0, 1, 0,
                              0xff);
            runtime.append(player.name);
            runtime.tell_room(destinationMap, player.roomNumber, user, movement.draggingUser, 0, 1, 0, 9);
            appendNormalArrival(direction, dragSuffix, runtime);
            runtime.tell_room(destinationMap, player.roomNumber, user, movement.draggingUser, 0, 1, 0, 0x0b);
            runtime.append("\r");
            runtime.tell_room(destinationMap, player.roomNumber, user, movement.draggingUser, 0, 1, 1, 0x0a);
        }

        void broadcastFailedSneak(int user, const PlayerRecord &player, std::uint32_t sourceMap,
                                  std::uint32_t sourceRoom, std::uint32_t destinationMap, std::uint32_t direction,
                                  std::string_view dragSuffix, MovementModeState &movement, MoveUserRuntime &runtime)
        {
            runtime.append(kClearLine);
            runtime.append(kYellow);
            if (direction == 8)
            {
                runtime.append(formatNative("You notice %s sneaking out upwards%s.\r", get_player_name(user, runtime),
                                            dragSuffix.data()));
            }
            else if (direction == 9)
            {
                runtime.append(formatNative("You notice %s sneaking out downwards%s.\r", get_player_name(user, runtime),
                                            dragSuffix.data()));
            }
            else
            {
                runtime.append(formatNative("You notice %s sneaking out to the %s%s.\r", get_player_name(user, runtime),
                                            direction_name(direction), dragSuffix.data()));
            }
            runtime.tell_room(sourceMap, sourceRoom, user, movement.draggingUser, 0, 1, 1, 0xff);

            runtime.append(kClearLine);
            runtime.append(kYellow);
            const auto opposite = kOppositeDirection[direction];
            if (opposite == 8)
            {
                runtime.append(formatNative("You notice %s sneak in from above%s.\r", get_player_name(user, runtime),
                                            dragSuffix.data()));
            }
            else if (opposite == 9)
            {
                runtime.append(formatNative("You notice %s sneak in from below%s.\r", get_player_name(user, runtime),
                                            dragSuffix.data()));
            }
            else
            {
                runtime.append(formatNative("You notice %s sneak in from the %s%s.\r", get_player_name(user, runtime),
                                            direction_name(opposite), dragSuffix.data()));
            }
            runtime.tell_room(destinationMap, get_player_room(user, runtime), user, movement.draggingUser, 0, 1, 1,
                              0xff);
        }

    } // namespace

    std::uint8_t move_user(int user, std::uint32_t direction, int mode, MovementModeState &movement,
                           AutocombatState &combat, const EvilEntry *evil, MessageCache &messages,
                           const CurrencyNames &currencyNames, const MoveUserSettings &settings,
                           MoveUserRuntime &runtime)
    {
        // TODO: fix (native behavior): direction is used as an unchecked index in
        // every ten-element room and direction table. Values above nine reproduce
        // the DLL's out-of-bounds access rather than a normal failed movement.
        auto *player = runtime.get_player(user);
        bool hiddenSuccess = false;
        std::uint8_t moved = 0;
        if (!player)
        {
            return 0;
        }

        clear_backstab_attack_type(user, combat);
        if ((player->flagsAt7C8 & 0x20u) != 0)
        {
            runtime.append("You can't seem to move anywhere!\r");
            runtime.tell_user(user);
            if (mode == 3)
            {
                runtime.stopFollowing(player->followingUserAt6AA, user);
            }
            return moved;
        }
        if ((player->flagsAt7C8 & 0x0200u) != 0)
        {
            runtime.append("You are too stunned to move anywhere!\r");
            runtime.tell_user(user);
            if (mode == 3)
            {
                runtime.stopFollowing(player->followingUserAt6AA, user);
            }
            return moved;
        }

        if (mode == 3)
        {
            if ((player->flagsAt6F4 & 0x0004u) != 0)
            {
                movement.sneaking = true;
                tellLine(user, runtime, kClearNormalWhite, "Sneaking...\r");
            }
            if (player->draggedUser != -1)
            {
                tellLine(user, runtime, kClearBrightWhite, "You may not drag someone while in a party!\r");
                movement.dragging = false;
                player->flagsAt6F4 &= 0xfffdu;
                player->draggedUser = -1;
            }
        }

        const auto sourceRoom = player->roomNumber;
        std::uint32_t destinationMap = player->mapNumber;
        const auto sourceMap = destinationMap;
        auto *room = runtime.get_room_data(sourceRoom, destinationMap);
        if (!room)
        {
            movement.sneaking = false;
            return moved;
        }

        player->movementBlockAt5F6 = 0;
        player->flagsAt6F4 &= 0xfbffu;
        player->flagsAt7C8 &= 0xfeffu;
        get_encumbrance_percent(-1, player, runtime, runtime);
        if (player->encumbrancePercent > 100)
        {
            tellLine(user, runtime, kClearBrightWhite, "You are too heavy to move!\r");
            if (mode == 3)
            {
                runtime.stopFollowing(player->followingUserAt6AA, user);
            }
            movement.sneaking = false;
            return moved;
        }

        std::string dragSuffix;
        if (movement.dragging)
        {
            auto *dragged = runtime.get_player(movement.draggingUser);
            if (!dragged)
            {
                player->flagsAt6F4 &= 0xfffdu;
                player->draggedUser = -1;
                dragSuffix = " (Dragging something)";
            }
            else
            {
                get_encumbrance_percent(-1, dragged, runtime, runtime);
                if (dragged->encumbrancePercent >= 101)
                {
                    tellLine(movement.draggingUser, runtime, kClearBrightWhite, "You are too heavy to be dragged!\r");
                    movement.dragging = false;
                    player->flagsAt6F4 &= 0xfffdu;
                    player->draggedUser = -1;
                }
                else if (dragged->healthAtB0 >= 1)
                {
                    movement.dragging = false;
                    player->flagsAt6F4 &= 0xfffdu;
                    player->draggedUser = -1;
                }
                else
                {
                    dragSuffix = formatNative(" (Dragging %s)", dragged->name);
                }
            }
        }

        if (movement.sneaking)
        {
            if (runtime.userHasAbility(186, -1, player))
            {
                hiddenSuccess = true;
            }
            else
            {
                const auto chance = calculate_stealth_chance(*player, 100, user, runtime, runtime, runtime);
                if (runtime.genrdn(0, 101) < chance)
                {
                    hiddenSuccess = true;
                }
                else
                {
                    player->flagsAt6F4 &= 0xfffbu;
                }
            }
        }

        const auto destinationRoom = room->exitRooms[direction];
        if (destinationRoom == 0)
        {
            tellLine(user, runtime, kClearLine, "There is no exit in that direction!\r");
            movement.draggingUser = -1;
            if (mode == 3 || mode == 4)
            {
                runtime.prfPrompt(user);
                runtime.tell_user(user);
            }
            movement.sneaking = false;
            return moved;
        }

        clear_search_flags(player, room);

        // Type 24 uses this stack slot without assigning it. Type 9 is the only
        // branch that initializes it in the native routine.
        // TODO: fix (native behavior): the spell-trap player message consumes
        // stale stack bytes as its numeric format argument.
        std::uint32_t trapDamage;
        MessageRecord *message = nullptr;
        bool immediateReturn = false;

        const auto setPlayerDestination = [&](int movingUser, std::uint32_t targetRoom)
        { set_player_room(movingUser, targetRoom, destinationMap, 0, runtime, runtime, settings.roomChange, runtime); };

        const auto defaultMovement = [&]()
        {
            if (!user_allowed_in_room(user, room->exitRooms[direction], destinationMap, room->roomType, false, combat,
                                      evil, settings.roomEntry, runtime))
            {
                runtime.append("You are not permitted in that room!\r");
                runtime.tell_user(user);
                return;
            }

            if (!hiddenSuccess)
            {
                if (runtime.giveMonstersFreeAttack(user))
                {
                    return;
                }
                if ((player->flagsAt7C8 & 0x20u) != 0 || (player->flagsAt7C8 & 0x0200u) != 0)
                {
                    if (mode == 3)
                    {
                        runtime.stopFollowing(player->followingUserAt6AA, user);
                    }
                    movement.sneaking = false;
                    immediateReturn = true;
                    return;
                }
            }

            room = runtime.get_room_data(sourceRoom, sourceMap);
            // TODO: fix (native behavior): the DLL dereferences this refreshed
            // source-room pointer without checking whether the lookup succeeded.
            moved = 1;
            player->flagsAt6F4 |= 0x0040u;
            setPlayerDestination(user, room->exitRooms[direction]);
            if (movement.dragging)
            {
                setPlayerDestination(movement.draggingUser, room->exitRooms[direction]);
            }

            if (mode != 3 && (!movement.sneaking || !hiddenSuccess))
            {
                runtime.displayEntryMovement(static_cast<int>(kOppositeDirection[direction]),
                                             room->exitRooms[direction], destinationMap);
            }
            if (mode == 3)
            {
                runtime.append(kClearNormalWhite);
                runtime.append(formatNative(" -- Following your Party leader %s --\r", direction_name(direction)));
                runtime.tell_user(user);
            }

            if (!hiddenSuccess)
            {
                player->movementBlockAt5F6 = 0;
                if (!movement.sneaking)
                {
                    broadcastOrdinaryMovement(user, *player, sourceMap, sourceRoom, destinationMap, direction,
                                              dragSuffix, movement, runtime);
                }
                else
                {
                    player->flagsAt6F4 &= 0xfffbu;
                    if (runtime.genrdn(0, 100) < static_cast<std::int16_t>(player->perception))
                    {
                        tellLine(user, runtime, kRed, "You make a sound as you enter the room!\r");
                    }
                    broadcastFailedSneak(user, *player, sourceMap, sourceRoom, destinationMap, direction, dragSuffix,
                                         movement, runtime);
                }

                runtime.append(kWhiteOnBlack);
                if (movement.dragging)
                {
                    runtime.append(kClearBrightWhite);
                    runtime.append(
                        formatNative("You are dragging %s.\r", get_player_name(movement.draggingUser, runtime)));
                }
                if (mode != 3 || (player->flagsAt700 & 1u) == 0)
                {
                    displayMovedRoom(user, direction, runtime);
                }

                if (movement.dragging)
                {
                    runtime.append(kClearBrightWhite);
                    runtime.append(formatNative("%s is dragging you around.\r", get_player_name(user, runtime)));
                    runtime.tell_user(movement.draggingUser);
                    displayMovedRoom(movement.draggingUser, direction, runtime);
                    runtime.prfPrompt(movement.draggingUser);
                    runtime.tell_user(movement.draggingUser);
                }
            }
            else if (mode != 3 || (player->flagsAt700 & 1u) == 0)
            {
                displayMovedRoom(user, direction, runtime);
            }

            if (!hiddenSuccess)
            {
                runtime.handleFollowingMonsters(user, sourceMap, sourceRoom, direction);
            }
        };

        const auto draggingBlocked = [&]()
        {
            if (movement.draggingUser == -1)
            {
                return false;
            }
            tellLine(user, runtime, kClearLine, "You may not drag anyone through this exit.\r");
            return true;
        };

        const auto restrictedDuringTournament = [&]()
        {
            if (settings.roomEntry.combatRoomPolicy != 2)
            {
                return false;
            }
            tellLine(user, runtime, kClearLine, "You may not go through this exit during tournament play!\r");
            return true;
        };

        const auto moveWithMessage = [&](const MessageRecord &movementMessage, bool typeTenFormatting, bool promptUsers)
        {
            setPlayerDestination(user, room->exitRooms[direction]);
            if (movement.dragging)
            {
                setPlayerDestination(movement.draggingUser, room->exitRooms[direction]);
            }

            // The name is looked up for each line; the destination line names the player's own room.
            const auto name = [&]
            {
                return typeTenFormatting ? yellowGreenPlayerName(get_player_name(user, runtime))
                                         : greenPlayerName(get_player_name(user, runtime));
            };
            const auto sourcePrefix = typeTenFormatting ? kClearLine : kClearBrightYellow;
            const auto destinationPrefix = typeTenFormatting ? kClearGreen : kClearBrightYellow;

            broadcastMessageLine(runtime, movementMessage, 2, sourcePrefix, sourceMap, fixedRoom(sourceRoom), user,
                                 movement.draggingUser, name, dragSuffix.c_str());
            if (typeTenFormatting)
            {
                runtime.clrprf();
            }
            broadcastMessageLine(
                runtime, movementMessage, 3, destinationPrefix, sourceMap, [&] { return player->roomNumber; }, user,
                movement.draggingUser, name, dragSuffix.c_str());
            if (typeTenFormatting)
            {
                runtime.clrprf();
                runtime.resetOutputBufferPointer();
            }

            if (!message_line(movementMessage, 1).empty())
            {
                runtime.append(typeTenFormatting ? kClearBrightYellow : kClearGreen);
                runtime.append(formatNative(message_line(movementMessage, 1), dragSuffix.c_str()));
                runtime.append("\r");
                if (typeTenFormatting)
                {
                    runtime.tell_user(user);
                }
            }
            displayMovedRoom(user, direction, runtime);
            if (promptUsers)
            {
                runtime.prfPrompt(user);
                runtime.tell_user(user);
            }

            if (movement.dragging)
            {
                tellDraggingUser(user, direction, movement, runtime, promptUsers);
            }
            moved = 1;
        };

        const auto exitType = room->exitTypes[direction];
        switch (exitType)
        {
        default:
        case 0:
        case 17:
        case 18:
        case 19:
        case 21:
            defaultMovement();
            break;

        case 1:
            if (draggingBlocked())
            {
                break;
            }
            if (mode == 3 || mode == 4)
            {
                defaultMovement();
            }
            else
            {
                tellLine(user, runtime, kBrightRed, "You need to cast a spell to go that way!\r");
            }
            break;

        case 2:
            if (draggingBlocked())
            {
                break;
            }
            if (static_cast<std::int16_t>(room->exitStates[direction]) == 0 || mode == 5)
            {
                defaultMovement();
            }
            else
            {
                tellLine(user, runtime, kBrightRed, "There is a closed door in that direction!\r");
            }
            break;

        case 3:
        {
            if (draggingBlocked())
            {
                break;
            }
            std::size_t slot = 0;
            for (; slot < 100; ++slot)
            {
                if (player->inventoryItems[slot] != room->exitParameters[direction])
                {
                    continue;
                }

                message = messages.get_message_data(room->exitVisibilityAt3B0[direction]);
                if (message)
                {
                    const auto name = fixedText(greenPlayerName(player->name));
                    broadcastMessageLine(runtime, *message, 2, kClearBrightYellow, sourceMap, fixedRoom(sourceRoom),
                                         user, -1, name, direction_name(direction));
                    broadcastMessageLine(runtime, *message, 3, kClearBrightYellow, sourceMap,
                                         fixedRoom(room->exitRooms[direction]), user, movement.draggingUser, name,
                                         direction_name(kOppositeDirection[direction]));
                }

                moved = 1;
                player->flagsAt6F4 |= 0x0040u;
                setPlayerDestination(user, room->exitRooms[direction]);
                if (message && !message_line(*message, 1).empty())
                {
                    appendLine(runtime, kClearGreen, message_line(*message, 1));
                }
                displayMovedRoom(user, direction, runtime);

                const auto *item = runtime.get_item_data(player->inventoryItems[slot]);
                std::int32_t uses = player->inventoryUses[slot];
                if (item)
                {
                    runtime.deductItemCharge(user, *item, uses);
                }
                movement.sneaking = false;
                return moved;
            }

            message = messages.get_message_data(static_cast<std::uint32_t>(
                static_cast<std::int32_t>(static_cast<std::int16_t>(room->exitStates[direction]))));
            if (!message)
            {
                runtime.append("You do not have the appropriate item to go that direction!\r");
                runtime.tell_user(user);
                break;
            }
            if (!message_line(*message, 1).empty())
            {
                appendLine(runtime, kClearBrightYellow, message_line(*message, 1));
                runtime.tell_user(user);
            }
            if (!message_line(*message, 2).empty())
            {
                broadcastMessageLine(runtime, *message, 2, kClearBrightYellow, player->mapNumber,
                                     fixedRoom(player->roomNumber), user, -1, fixedText(greenPlayerName(player->name)));
            }
            break;
        }

        case 4:
        {
            if (draggingBlocked())
            {
                break;
            }
            Currency toll{};
            toll.gold = room->exitParameters[direction];
            if (check_currency(user, toll, runtime, settings.currencyRates))
            {
                runtime.append(kWhiteOnBlack);
                hiddenSuccess = false;
                runtime.append("You just paid");
                deduct_currency(user, toll, true, runtime, runtime, currencyNames, settings.currencyRates);
                runtime.append(" in toll charges.\r");
                runtime.tell_user(user);
                defaultMovement();
            }
            else
            {
                runtime.append(formatNative(
                    "You do not have enough to cover the toll of %d %s.\r",
                    static_cast<std::int32_t>(room->exitParameters[direction]),
                    proper_currency_name(static_cast<std::int32_t>(room->exitParameters[direction]), 2, currencyNames)
                        .data()));
                runtime.tell_user(user);
            }
            break;
        }

        case 5:
            if (room->exitParameters[direction] == 0 || hiddenSuccess)
            {
                defaultMovement();
                break;
            }
            if (!user_allowed_in_room(user, room->exitRooms[direction], destinationMap, room->roomType, false, combat,
                                      evil, settings.roomEntry, runtime))
            {
                runtime.append("You are not permitted in that room!\r");
                runtime.tell_user(user);
                break;
            }
            message = messages.get_message_data(room->exitParameters[direction]);
            if (!message)
            {
                defaultMovement();
                break;
            }
            setPlayerDestination(user, room->exitRooms[direction]);
            if (movement.dragging)
            {
                auto *dragged = runtime.get_player(movement.draggingUser);
                clear_search_flags(dragged, room);
                setPlayerDestination(movement.draggingUser, room->exitRooms[direction]);
            }
            {
                // The name is looked up for each line and the destination room after the arrival text.
                const auto name = [&] { return greenPlayerName(get_player_name(user, runtime)); };
                broadcastMessageLine(runtime, *message, 2, kClearBrightYellow, sourceMap, fixedRoom(sourceRoom), user,
                                     movement.draggingUser, name, dragSuffix.c_str());
                broadcastMessageLine(
                    runtime, *message, 3, kClearBrightYellow, sourceMap, [&] { return get_player_room(user, runtime); },
                    user, movement.draggingUser, name, dragSuffix.c_str());
            }
            if (!message_line(*message, 1).empty())
            {
                runtime.append(kClearGreen);
                runtime.append(formatNative(message_line(*message, 1), dragSuffix.c_str()));
                runtime.append("\r");
            }
            displayMovedRoom(user, direction, runtime);
            if (movement.dragging)
            {
                tellDraggingUser(user, direction, movement, runtime, false);
            }
            moved = 1;
            break;

        case 6:
            if ((room->exitParameters[direction] & 0x0du) != 0)
            {
                defaultMovement();
            }
            else
            {
                runtime.append("There is no exit in that direction!\r");
                runtime.tell_user(user);
            }
            break;

        case 7:
            if (room->exitParameters[direction] == 1)
            {
                tellLine(user, runtime, kBrightRed, "The door is Closed!\r");
            }
            else if (room->exitParameters[direction] == 2)
            {
                tellLine(user, runtime, kBrightRed, "The door is closed!\r");
            }
            else
            {
                defaultMovement();
            }
            break;

        case 8:
            destinationMap = room->exitParameters[direction];
            if (runtime.addonAvailable(destinationMap))
            {
                defaultMovement();
            }
            else
            {
                runtime.append(kClearLine);
                runtime.append(formatNative("%sYour sysop must purchase the %s%s%s before you may move "
                                            "through this exit.\r",
                                            kNormalWhite.data(), kBrightWhite.data(),
                                            addon_requirement_name(destinationMap).data(), kNormalWhite.data()));
                runtime.tell_user(user);
            }
            break;

        case 9:
        {
            const auto state = static_cast<std::int16_t>(room->exitStates[direction]);
            if (state == 1 || state == 4)
            {
                defaultMovement();
                break;
            }
            if (state == 2 && mode != 7)
            {
                runtime.append("There is no exit in that direction!\r");
                runtime.tell_user(user);
                break;
            }
            if (state != 0 && state != 2 && state != 3)
            {
                break;
            }

            trapDamage = static_cast<std::uint32_t>(
                runtime.genrdn(static_cast<std::int32_t>(room->exitParameters[direction] >> 1),
                               static_cast<std::int32_t>(room->exitParameters[direction] + 1u)));
            player->healthAtB0 = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->healthAtB0) -
                                                           static_cast<std::uint16_t>(trapDamage));

            message = messages.get_message_data(room->exitVisibilityAt3B0[direction]);
            if (message)
            {
                const auto name = fixedText(greenPlayerName(player->name));
                broadcastMessageLine(runtime, *message, 2, kClearBrightYellow, sourceMap, fixedRoom(sourceRoom), user,
                                     -1, name);
                broadcastMessageLine(runtime, *message, 3, kClearBrightYellow, sourceMap,
                                     fixedRoom(room->exitRooms[direction]), user, movement.draggingUser, name);
            }

            static_cast<void>(user_allowed_in_room(user, room->exitRooms[direction], destinationMap, room->roomType,
                                                   false, combat, evil, settings.roomEntry, runtime));
            moved = 1;
            player->flagsAt6F4 |= 0x0040u;
            setPlayerDestination(user, room->exitRooms[direction]);
            if (message)
            {
                if (!message_line(*message, 1).empty())
                {
                    runtime.append(kClearGreen);
                    runtime.append(formatNative(message_line(*message, 1), trapDamage));
                    runtime.append("\r");
                }
                displayMovedRoom(user, direction, runtime);
            }
            break;
        }

        case 10:
            if (mode != 3 && mode != 4)
            {
                runtime.append("There is no exit in that direction!\r");
                runtime.tell_user(user);
                break;
            }
            if (room->exitVisibilityAt3B0[direction] == 0)
            {
                defaultMovement();
                break;
            }
            message = messages.get_message_data(room->exitVisibilityAt3B0[direction]);
            if (!message)
            {
                defaultMovement();
                break;
            }
            if (!user_allowed_in_room(user, room->exitRooms[direction], destinationMap, room->roomType, false, combat,
                                      evil, settings.roomEntry, runtime))
            {
                runtime.append("You are not permitted in that room!\r");
                runtime.tell_user(user);
                break;
            }
            moveWithMessage(*message, true, true);
            break;

        case 11:
            if (room->exitParameters[direction] == 1)
            {
                tellLine(user, runtime, kBrightRed, "The gate is Closed!\r");
            }
            else if (room->exitParameters[direction] == 2)
            {
                tellLine(user, runtime, kBrightRed, "The gate is closed!\r");
            }
            else
            {
                defaultMovement();
            }
            break;

        case 12:
            runtime.append("There is no exit in that direction!\r");
            runtime.tell_user(user);
            break;

        case 13:
        {
            if (draggingBlocked() || restrictedDuringTournament())
            {
                break;
            }
            const auto required = room->exitParameters[direction];
            const auto excluded = static_cast<std::int16_t>(room->exitStates[direction]);
            if ((required != 0 && required == player->classId) ||
                (required == 0 && (excluded == 0 || excluded != player->classId)))
            {
                defaultMovement();
            }
            else
            {
                tellLine(user, runtime, kClearLine, "You may not go through this exit!\r");
            }
            break;
        }

        case 14:
        {
            if (draggingBlocked() || restrictedDuringTournament())
            {
                break;
            }
            const auto required = room->exitParameters[direction];
            const auto excluded = static_cast<std::int16_t>(room->exitStates[direction]);
            if ((required != 0 && required == player->raceId) ||
                (required == 0 && (excluded == 0 || excluded != player->raceId)))
            {
                defaultMovement();
            }
            else
            {
                tellLine(user, runtime, kClearLine, "You may not go through this exit!\r");
            }
            break;
        }

        case 15:
        {
            if (draggingBlocked() || restrictedDuringTournament())
            {
                break;
            }
            const auto minimum = room->exitParameters[direction];
            const auto maximum = static_cast<std::int16_t>(room->exitStates[direction]);
            if (minimum != 0 && minimum > player->level)
            {
                tellLine(user, runtime, kClearLine, "You have not progressed far enough to go through this exit!\r");
            }
            else if (maximum == 0 || static_cast<std::int32_t>(player->level) <= maximum)
            {
                defaultMovement();
            }
            else
            {
                tellLine(user, runtime, kClearLine, "You have progressed too far to go through this exit!\r");
            }
            break;
        }

        case 16:
            if (room->exitVisibilityAt3B0[direction] == 0)
            {
                defaultMovement();
                break;
            }
            runtime.append(kClearLine);
            message = messages.get_message_data(room->exitParameters[direction]);
            if (!message || message_line(*message, 3).empty())
            {
                runtime.append("You may not pass through that exit at this point in time.");
            }
            else
            {
                runtime.append(formatNative(message_line(*message, 3), direction_name(direction)));
            }
            runtime.append("\r");
            runtime.tell_user(user);
            break;

        case 20:
        {
            if (draggingBlocked() || restrictedDuringTournament())
            {
                break;
            }
            const auto maximumGood = static_cast<std::int16_t>(room->exitParameters[direction]);
            const auto minimumEvil = static_cast<std::int16_t>(room->exitStates[direction]);
            if (player->legalScore < maximumGood)
            {
                tellLine(user, runtime, kClearLine, "You are too good to go through this exit!\r");
            }
            else if (player->legalScore <= minimumEvil)
            {
                defaultMovement();
            }
            else
            {
                tellLine(user, runtime, kClearLine, "You are too evil to go through this exit!\r");
            }
            break;
        }

        case 22:
            if (room->exitParameters[direction] != 0)
            {
                runtime.room_cast_on_user(user, static_cast<std::uint16_t>(room->exitParameters[direction]));
                if (player->healthAtB0 < 0 || (player->flagsAt7C8 & 0x20u) != 0 || (player->flagsAt7C8 & 0x0200u) != 0)
                {
                    break;
                }
                if (room->exitVisibilityAt3B0[direction] != 0)
                {
                    message = messages.get_message_data(room->exitVisibilityAt3B0[direction]);
                    if (message)
                    {
                        if (!message_line(*message, 1).empty())
                        {
                            appendLine(runtime, kClearLine, message_line(*message, 1));
                            runtime.tell_user(user);
                        }
                        if (!message_line(*message, 2).empty())
                        {
                            broadcastMessageLine(runtime, *message, 2, kClearLine, player->mapNumber,
                                                 fixedRoom(player->roomNumber), user, -1,
                                                 fixedText(formatNative("%s", player->name)));
                        }
                    }
                }
            }
            defaultMovement();
            break;

        case 23:
        {
            bool allowed = false;
            const auto ability = room->exitParameters[direction];
            if (ability != 0 && runtime.userHasAbility(ability, -1, player))
            {
                const auto value = runtime.get_user_ability_value(ability, -1, player, 0, nullptr);
                allowed = value >= static_cast<std::int16_t>(room->exitStates[direction]) &&
                          static_cast<std::uint32_t>(value) <= room->exitVisibilityAt3B0[direction];
            }
            if (allowed)
            {
                defaultMovement();
                break;
            }
            if (room->exitMessages[direction] == 0)
            {
                break;
            }
            message = messages.get_message_data(room->exitMessages[direction]);
            if (!message)
            {
                break;
            }
            if (!message_line(*message, 1).empty())
            {
                appendLine(runtime, kClearLine, message_line(*message, 1));
                runtime.tell_user(user);
            }
            if (!message_line(*message, 2).empty())
            {
                broadcastMessageLine(runtime, *message, 2, kClearLine, player->mapNumber, fixedRoom(player->roomNumber),
                                     user, -1, fixedText(formatNative("%s", player->name)));
            }
            break;
        }

        case 24:
        {
            const auto state = static_cast<std::int16_t>(room->exitStates[direction]);
            if (state == 1 || state == 4)
            {
                defaultMovement();
                break;
            }
            if (state == 2 && mode != 7)
            {
                runtime.append("There is no exit in that direction!\r");
                runtime.tell_user(user);
                break;
            }
            if (state != 0 && state != 2 && state != 3)
            {
                break;
            }

            message = messages.get_message_data(room->exitMessages[direction]);
            if (message)
            {
                const auto name = fixedText(greenPlayerName(player->name));
                broadcastMessageLine(runtime, *message, 2, {}, sourceMap, fixedRoom(sourceRoom), user, -1, name,
                                     nullptr, true);
                broadcastMessageLine(runtime, *message, 3, {}, sourceMap, fixedRoom(room->exitRooms[direction]), user,
                                     movement.draggingUser, name, nullptr, true);
            }

            // TODO: fix (native behavior): 004187DD dereferences the message
            // pointer even when get_message_data returned null. Keep the unchecked
            // access visible so an adapter does not silently turn this into a
            // missing-message fallback.
            if (!message_line(*message, 1).empty())
            {
                runtime.append(kClearGreen);
                runtime.append(formatNative(message_line(*message, 1), trapDamage));
                runtime.append("\r");
                runtime.tell_user(user);
            }

            runtime.room_cast_on_user(user, static_cast<std::uint16_t>(room->exitParameters[direction]));
            moved = 1;
            player = runtime.get_player(user);
            // Native immediately reads the refreshed player pointer.
            if (player->roomNumber == sourceRoom && player->mapNumber == sourceMap)
            {
                player->flagsAt6F4 |= 0x0040u;
                setPlayerDestination(user, room->exitRooms[direction]);
            }
            displayMovedRoom(user, direction, runtime);
            break;
        }
        }

        if (immediateReturn)
        {
            return moved;
        }

        // Exit type 22 always performs its post-movement cast and destination
        // message, including branches where the pre-cast prevented movement.
        if (room->exitTypes[direction] == 22)
        {
            if (room->exitStates[direction] != 0)
            {
                runtime.room_cast_on_user(user, room->exitStates[direction]);
            }
            if (room->exitVisibilityAt3B0[direction] != 0)
            {
                message = messages.get_message_data(room->exitVisibilityAt3B0[direction]);
                if (message && !message_line(*message, 3).empty())
                {
                    runtime.append(kClearLine);
                    runtime.append(formatNative(message_line(*message, 3), player->name));
                    runtime.append("\r");
                    runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
                }
            }
        }

        movement.draggingUser = -1;
        if (mode == 3 || mode == 4)
        {
            runtime.prfPrompt(user);
            runtime.tell_user(user);
        }
        movement.sneaking = false;
        return moved;
    }

} // namespace wccmmud
