#include "exit_spell_methods.hpp"
#include "direction_aliases.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::array<std::size_t, 10> opposite{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};

    } // namespace

    // 0046d0ad. A matching reciprocal door or gate is opened and queued
    // independently before its room is notified.
    void fling_open_exit(RoomRecord &room, std::size_t exit, int excludedUser, RoomRecords &rooms,
                         ExitUpdateQueue &updates, ExitUpdateScheduler &scheduler, RoomBroadcast &output)
    {
        if (exit >= 10)
        {
            return;
        }
        // 0046d0c9/0046d151: `cmp dword, 1; jle` clamps both countdowns with a
        // SIGNED compare, so values with the high bit set become 1.
        const auto countdown = [](std::uint32_t value)
        { return static_cast<std::int32_t>(value) > 1 ? static_cast<std::int32_t>(value) : std::int32_t{1}; };
        room.dirty = 1;
        room.exitParameters[exit] = 0;
        add_exit_to_list(room.roomNumber, room.mapNumber, static_cast<std::uint32_t>(exit),
                         countdown(room.exitVisibilityAt3B0[exit]), updates, scheduler);

        const auto originalRoomNumber = room.roomNumber;
        const auto adjacentRoomNumber = room.exitRooms[exit];
        const auto mapNumber = room.mapNumber;
        const auto kind = room.exitTypes[exit] == 7 ? "door" : "gate";
        auto *adjacent = rooms.get_room_data(adjacentRoomNumber, mapNumber);
        const auto reverse = opposite[exit];
        if (!adjacent || adjacent->exitRooms[reverse] != originalRoomNumber ||
            (adjacent->exitTypes[reverse] != 7 && adjacent->exitTypes[reverse] != 11))
        {
            return;
        }

        add_exit_to_list(adjacent->roomNumber, adjacent->mapNumber, static_cast<std::uint32_t>(reverse),
                         countdown(adjacent->exitVisibilityAt3B0[reverse]), updates, scheduler);
        adjacent->dirty = 1;
        adjacent->exitParameters[reverse] = 0;

        output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
        if (exit == 8)
        {
            output.append(std::string("The ") + kind + " above you just flew open.\r");
        }
        else if (exit == 9)
        {
            output.append(std::string("The ") + kind + " below you just flew open.\r");
        }
        else
        {
            output.append(std::string("The ") + kind + " to the " + direction_name(reverse) + " just flew open.\r");
        }
        output.tell_room(adjacent->mapNumber, adjacent->roomNumber, excludedUser, -1, 0, 1, 1, 0xff);
    }

    // 0043fd28. Only door and gate exit types participate. One failure message is
    // sent for every qualifying exit whose independent roll misses.
    std::int32_t bash_exits_with_spell(int user, RoomRecord *room, std::int32_t chance, RoomRecords &rooms,
                                       ExitUpdateQueue &updates, ExitUpdateScheduler &scheduler, RoomBroadcast &output,
                                       RandomSource &random)
    {
        if (!room)
        {
            return 0;
        }
        chance = std::min(chance, 110);
        std::int32_t opened = 0;
        for (std::size_t exit = 0; exit < 10; ++exit)
        {
            if (room->exitRooms[exit] == 0 || (room->exitTypes[exit] != 7 && room->exitTypes[exit] != 11))
            {
                continue;
            }
            const auto threshold = chance + static_cast<std::int16_t>(room->exitStates[exit]);
            if (random.genrdn(0, 100) < threshold)
            {
                ++opened;
                fling_open_exit(*room, exit, user, rooms, updates, scheduler, output);
            }
            else
            {
                output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                              "\x1b[[\x1b[0;36m| \b \b \b \b]");
                output.append("Your spell fails to bash one of the exits!\r"); // 00485b6f
                output.tell_user(user);
            }
        }
        return opened;
    }

} // namespace wccmmud
