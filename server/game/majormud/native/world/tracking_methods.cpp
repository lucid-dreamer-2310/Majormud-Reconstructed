#include "tracking_methods.hpp"
#include "direction_aliases.hpp"

#include <array>

namespace wccmmud
{
    namespace
    {

        constexpr auto failureHeader = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                       "\x1b[[\x1b[1;31m| \b \b \b \b]";

        void appendFailure(int user, BufferedGameOutput &output)
        {
            output.append(failureHeader);
            output.append("Your tracking skills fail you this time.\r");
            output.tell_user(user);
        }

        void appendTrack(std::string_view name, std::size_t direction, int user, BufferedGameOutput &output)
        {
            output.append(name);
            output.append(" went ");
            output.append(direction_name(direction));
            output.append(" from here.\r");
            output.tell_user(user);
        }

    } // namespace

    // 0041dabb.
    void track_player(int trackedUser, int viewingUser, PlayerRecords &players, RoomRecords &rooms,
                      RandomSource &random, BufferedGameOutput &output)
    {
        const auto *tracked = players.get_player(trackedUser);
        const auto *viewer = players.get_player(viewingUser);
        if (!tracked || !viewer)
        {
            appendFailure(viewingUser, output);
            return;
        }

        bool found = false;
        for (std::size_t history = 1; history < 20; ++history)
        {
            if (tracked->previousRooms[history] != viewer->roomNumber ||
                tracked->previousMaps[history] != viewer->mapNumber)
            {
                continue;
            }
            const auto *room = rooms.get_room_data(viewer->roomNumber, viewer->mapNumber);
            if (!room)
            {
                continue;
            }
            for (std::size_t direction = 0; direction < 10; ++direction)
            {
                if (room->exitRooms[direction] == 0 ||
                    room->exitRooms[direction] != tracked->previousRooms[history - 1])
                {
                    continue;
                }
                if (random.genrdn(0, 100) < viewer->tracking)
                {
                    found = true;
                    appendTrack(std::string_view(tracked->name), direction, viewingUser, output);
                }
            }
        }
        if (!found)
        {
            appendFailure(viewingUser, output);
        }
    }

    // 0041dc6f.
    void track_monster(std::uint32_t monsterNumber, int viewingUser, MonsterRecords &monsters, PlayerRecords &players,
                       RoomRecords &rooms, RandomSource &random, BufferedGameOutput &output)
    {
        const auto *monster = monsters.get_monster_data(monsterNumber);
        const auto *viewer = players.get_player(viewingUser);
        if (!monster || !viewer)
        {
            appendFailure(viewingUser, output);
            return;
        }

        bool found = false;
        for (std::size_t history = 1; history < 10; ++history)
        {
            if (monster->previousRoomsAt38[history] != viewer->roomNumber)
            {
                continue;
            }
            const auto *room = rooms.get_room_data(viewer->roomNumber, viewer->mapNumber);
            if (!room)
            {
                continue;
            }
            for (std::size_t direction = 0; direction < 10; ++direction)
            {
                if (room->exitRooms[direction] == 0 ||
                    room->exitRooms[direction] != monster->previousRoomsAt38[history - 1])
                {
                    continue;
                }
                if (random.genrdn(0, 100) < viewer->tracking)
                {
                    found = true;
                    appendTrack(std::string_view(monster->name), direction, viewingUser, output);
                }
            }
        }
        if (!found)
        {
            appendFailure(viewingUser, output);
        }
    }

    void TrackCommandRuntime::trackPlayerTarget(int target, int user)
    {
        track_player(target, user, *this, *this, *this, *this);
    }

    void TrackCommandRuntime::trackMonsterTarget(std::uint32_t target, int user)
    {
        track_monster(target, user, *this, *this, *this, *this, *this);
    }

    void TrackCommandRuntime::applyTrackDelay(int user)
    {
        add_delay(user, 1, *this, *this);
    }

    // 0045273d.
    std::uint32_t cmd_track(PlayerRecord *player, TrackCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        player->flagsAt6F4 &= 0xfbffU;
        player->flagsAt7C8 &= 0xfeffU;

        const int user = runtime.currentUser();
        if (runtime.argumentCount() == 1)
        {
            runtime.append("\x1b[[\x1b[1;31;40m| \b \b \b \b \b]");
            runtime.append("Syntax: TRACK {monster}\r");
            runtime.tell_user(user);
            return 1;
        }

        runtime.rstrin();
        auto target = runtime.findActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1), 0x83);
        if ((target.type & 0x20U) != 0)
        {
            runtime.terminateMultipleMatches(false);
            return 1;
        }
        runtime.terminateMultipleMatches(true);
        if (target.type == 0)
        {
            target = runtime.findAnyActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1));
        }

        if (target.type == 1)
        {
            runtime.trackPlayerTarget(static_cast<int>(target.number), user);
        }
        else if (target.type == 2)
        {
            runtime.trackMonsterTarget(target.number, user);
        }
        else
        {
            appendFailure(user, runtime);
        }
        runtime.applyTrackDelay(user);
        return 2;
    }

} // namespace wccmmud
