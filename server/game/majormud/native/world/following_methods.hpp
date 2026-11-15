#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    class FollowingRuntime : public BufferedGameOutput, public GameSessions, public PlayerRecords
    {
        public:
            virtual void removeFromGroup(int user) = 0;
            virtual void prfPrompt(int user) = 0;
    };

    // followerUser == -1 detaches every active follower of leaderUser.
    void stop_following(int leaderUser, int followerUser, FollowingRuntime &runtime);

    class FollowingMonsterRuntime : public PlayerRecords,
                                    public RoomRecords,
                                    public MonsterRecords,
                                    public TextPrimitives,
                                    public RandomSource
    {
        public:
            virtual void moveMonster(std::uint32_t monster, int direction, int sourceExit, bool forced) = 0;
    };

    void handle_following_monsters(int user, std::uint32_t map, std::uint32_t room, int direction,
                                   FollowingMonsterRuntime &runtime);

} // namespace wccmmud
