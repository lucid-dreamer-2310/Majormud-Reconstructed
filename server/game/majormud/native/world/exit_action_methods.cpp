#include "exit_action_methods.hpp"
#include "direction_aliases.hpp"

#include "utility_methods.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::array<std::size_t, 10> kOppositeDirection{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};
        constexpr auto kClearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto kClearBrightWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                           "\x1b[[\x1b[1;37m| \b \b \b \b]";

        // prf("Action number: %d Exit: %d Room: %d\n", action, exit, room): one prf.
        void append_action_trace(std::int32_t actionNumber, std::int32_t exit, std::uint32_t room,
                                 BufferedGameOutput &output)
        {
            output.append("Action number: " + std::to_string(actionNumber) + " Exit: " + std::to_string(exit) +
                          " Room: " + std::to_string(static_cast<std::int32_t>(room)) + "\n");
        }

        void finish_exit_action(int user, ExitActionRuntime &runtime)
        {
            runtime.prfPrompt(user);
            runtime.tell_user(user);
            runtime.resetMessageBank();
            if (runtime.bufferDiagnosticsEnabled() && runtime.diagnosticMode(user) == 3)
            {
                runtime.displayBufferStatistics();
            }
        }

        void toggle_timed_exit(RoomRecord &room, std::size_t exit, ExitUpdateQueue &updates, ExitActionRuntime &runtime)
        {
            room.dirty = 1;
            room.exitParameters[exit] = room.exitParameters[exit] == 0 ? 2u : 0u;
            const auto countdown = room.exitVisibilityAt3B0[exit] > 1 ? room.exitVisibilityAt3B0[exit] : 1u;
            add_exit_to_list(room.roomNumber, room.mapNumber, static_cast<std::uint32_t>(exit),
                             static_cast<std::int32_t>(countdown), updates, runtime);

            auto *adjacent = runtime.get_room_data(room.exitRooms[exit], room.mapNumber);
            if (!adjacent)
            {
                return;
            }
            const auto reverse = kOppositeDirection[exit];
            if (adjacent->exitRooms[reverse] != room.roomNumber ||
                (adjacent->exitTypes[reverse] != 7 && adjacent->exitTypes[reverse] != 11))
            {
                return;
            }

            adjacent->dirty = 1;
            adjacent->exitParameters[reverse] = adjacent->exitParameters[reverse] == 0 ? 2u : 0u;
            const auto reverseCountdown =
                adjacent->exitVisibilityAt3B0[reverse] > 1 ? adjacent->exitVisibilityAt3B0[reverse] : 1u;
            add_exit_to_list(adjacent->roomNumber, adjacent->mapNumber, static_cast<std::uint32_t>(reverse),
                             static_cast<std::int32_t>(reverseCountdown), updates, runtime);
        }

        void open_hidden_exit(RoomRecord &room, std::size_t exit, std::int32_t actionNumber, ExitUpdateQueue &updates,
                              MessageCache &messages, ExitActionRuntime &runtime)
        {
            auto flags = room.exitParameters[exit];
            const bool stateIsNonnegative = static_cast<std::int16_t>(room.exitStates[exit]) >= 0;

            if (actionNumber == 0)
            {
                flags &= ~0x3ff0u;
            }
            else if (actionNumber >= 1 && actionNumber <= 9)
            {
                const auto currentBit = 1u << (actionNumber + 3);
                const auto nextBit = 1u << (actionNumber + 4);
                if (!stateIsNonnegative || (flags & nextBit) == 0)
                {
                    flags &= ~currentBit;
                }
            }
            else if (actionNumber == 10)
            {
                flags &= ~0x2000u;
            }

            if ((flags & 0x3ff0u) == 0)
            {
                flags = 8;
                add_exit_to_list(room.roomNumber, room.mapNumber, static_cast<std::uint32_t>(exit), 1, updates,
                                 runtime);
                runtime.append(kClearBrightWhite);

                const MessageRecord *message = nullptr;
                if (room.exitVisibilityAt3B0[exit] != 0)
                {
                    message = messages.get_message_data(room.exitVisibilityAt3B0[exit]);
                }
                if (!message)
                {
                    // prf("A concealed passage opens to the %s.\r", direction): one prf.
                    runtime.append("A concealed passage opens to the " + std::string(direction_name(exit)) + ".\r");
                }
                else if (!message_line(*message, 1).empty())
                {
                    runtime.appendDirectionFormat(message_line(*message, 1), direction_name(exit));
                    runtime.append("\r");
                }
                runtime.tell_room(room.mapNumber, room.roomNumber, -1, -1, 0, 1, 1, 0xff);
            }

            room.dirty = 1;
            room.exitParameters[exit] = flags;
            if (runtime.diagnosticMode(runtime.currentUser()) != 0)
            {
                display_hidden_exit_status(flags, runtime);
            }
        }

        void move_room_through_exit(RoomRecord *&room, std::size_t exit, ExitActionRuntime &runtime)
        {
            const auto originalRoom = room->roomNumber;
            const auto originalMap = room->mapNumber;

            for (int user = 0; user < runtime.terminalCount(); ++user)
            {
                if (!is_active_game_user(user, runtime))
                {
                    continue;
                }
                auto *player = runtime.get_player(user);
                if (!player || player->roomNumber != originalRoom || player->mapNumber != originalMap)
                {
                    continue;
                }
                runtime.moveUser(user, static_cast<std::int32_t>(exit), 7);
            }

            if (room->roomNumber != originalRoom || room->mapNumber != originalMap)
            {
                room = runtime.get_room_data(originalRoom, originalMap);
            }

            for (std::size_t slot = 0; slot < 15; ++slot)
            {
                // TODO: fix (native behavior): a failed room refresh leaves a null
                // pointer that the next slot dereferences. The original assumes the
                // source room remains loadable while this movement loop is active.
                if (room->monsterIds[slot] == 0)
                {
                    continue;
                }
                runtime.moveMonsterForExit(room->monsterIds[slot], static_cast<std::int32_t>(exit), -1, true);
                if (room->roomNumber != originalRoom || room->mapNumber != originalMap)
                {
                    room = runtime.get_room_data(originalRoom, originalMap);
                }
            }
        }

    } // namespace

    // 0046c573. Apply a scripted action to one room exit, preserving the native
    // hidden-exit masks, reciprocal timed-exit mutation and movement/cache order.
    void perform_exit_action(RoomRecord *room, std::uint32_t messageNumber, std::int32_t actionNumber,
                             std::int32_t exit, ExitUpdateQueue &updates, MessageCache &messages,
                             ExitActionRuntime &runtime)
    {
        const int user = runtime.currentUser();
        auto *player = runtime.get_player(user);
        const auto exitIndex = static_cast<std::size_t>(exit);

        if (runtime.diagnosticMode(user) != 0)
        {
            append_action_trace(actionNumber, exit, room->roomNumber, runtime);
            runtime.tell_user(user);
        }

        const MessageRecord *actionMessage = nullptr;
        if (messageNumber != 0)
        {
            actionMessage = messages.get_message_data(messageNumber);
        }
        if (actionMessage)
        {
            if (!message_line(*actionMessage, 2).empty())
            {
                runtime.append(kClearLine);
                runtime.appendNameFormat(message_line(*actionMessage, 2), player->name);
                runtime.append("\r");
                runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
            }
            if (!message_line(*actionMessage, 1).empty())
            {
                runtime.append(kClearLine);
                // prf("%s\r", line1): one prf.
                runtime.append(std::string(message_line(*actionMessage, 1)) + "\r");
                runtime.tell_user(user);
            }
        }

        switch (room->exitTypes[exitIndex])
        {
        case 6:
            open_hidden_exit(*room, exitIndex, actionNumber, updates, messages, runtime);
            break;
        case 7:
        case 11:
            toggle_timed_exit(*room, exitIndex, updates, runtime);
            break;
        case 9:
        case 24:
            if (static_cast<std::int16_t>(room->exitStates[exitIndex]) == 2)
            {
                move_room_through_exit(room, exitIndex, runtime);
                if (runtime.bufferDiagnosticsEnabled() && runtime.diagnosticMode(user) == 3)
                {
                    runtime.displayBufferStatistics();
                }
                return;
            }
            break;
        default:
            break;
        }

        finish_exit_action(user, runtime);
    }

} // namespace wccmmud
