#include "following_methods.hpp"

namespace wccmmud
{
    namespace
    {

        constexpr auto clearBlue = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[1;34m| \b \b \b \b]";

        void tell_no_longer_following(int follower, int leader, FollowingRuntime &runtime)
        {
            runtime.append(clearBlue);
            // 0041dec2 / 0041df30: resolve the leader before formatting any of
            // the notification, while only the ANSI prefix is in the shared buffer.
            const auto *leaderRecord = runtime.get_player(leader);
            runtime.append("You are no longer following ");
            if (leaderRecord)
            {
                runtime.append(leaderRecord->name);
            }
            runtime.append(".\r");
            runtime.prfPrompt(follower);
            runtime.tell_user(follower);
        }

    } // namespace

    // 0041de75.
    void stop_following(int leaderUser, int followerUser, FollowingRuntime &runtime)
    {
        if (followerUser != -1)
        {
            auto *follower = runtime.get_player(followerUser);
            if (!follower || follower->followingUserAt6AA != leaderUser)
            {
                return;
            }
            runtime.removeFromGroup(followerUser);
            follower->followingUserAt6AA = -1;
            tell_no_longer_following(followerUser, leaderUser, runtime);
            return;
        }

        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, runtime))
            {
                continue;
            }
            auto *follower = runtime.get_player(user);
            if (!follower || follower->followingUserAt6AA != leaderUser)
            {
                continue;
            }
            follower->followingUserAt6AA = -1;
            runtime.removeFromGroup(user);
            if (leaderUser == user)
            {
                continue;
            }
            tell_no_longer_following(user, leaderUser, runtime);
            runtime.clrprf();
        }
        runtime.removeFromGroup(leaderUser);
    }

    // 004295c4. The room record is reloaded when a cache operation has replaced
    // the pointed-to slot with a different map/room record.
    void handle_following_monsters(int user, std::uint32_t map, std::uint32_t room, int direction,
                                   FollowingMonsterRuntime &runtime)
    {
        auto *roomRecord = runtime.get_room_data(room, map);
        const auto *player = runtime.get_player(user);
        if (!roomRecord || !player)
        {
            return;
        }

        for (int slot = 0; slot < 15; ++slot)
        {
            if (roomRecord->roomNumber != room || roomRecord->mapNumber != map)
            {
                roomRecord = runtime.get_room_data(room, map);
                // 00429618 dereferences the reload result unconditionally.
                // Preserve the native fault on a failed replacement lookup.
            }
            if (roomRecord->monsterIds[slot] == 0)
            {
                continue;
            }
            const auto *monster = runtime.get_monster_data(roomRecord->monsterIds[slot]);
            if (!monster || runtime.sameas(player->name, monster->ownerName) == 0)
            {
                continue;
            }
            if (runtime.genrdn(0, 100) >= monster->followChanceAt108)
            {
                continue;
            }
            runtime.moveMonster(monster->number, direction, -1, false);
        }
    }

} // namespace wccmmud
