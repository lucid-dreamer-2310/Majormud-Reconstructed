#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    void track_player(int trackedUser, int viewingUser, PlayerRecords &players, RoomRecords &rooms,
                      RandomSource &random, BufferedGameOutput &output);
    void track_monster(std::uint32_t monsterNumber, int viewingUser, MonsterRecords &monsters, PlayerRecords &players,
                       RoomRecords &rooms, RandomSource &random, BufferedGameOutput &output);

    struct TrackTargetResult
    {
            std::uint32_t number = 0;
            std::uint32_t type = 0;
    };

    class TrackCommandRuntime : public PlayerRecords,
                                public RoomRecords,
                                public MonsterRecords,
                                public RandomSource,
                                public BufferedGameOutput,
                                public TerminalEcho
    {
        public:
            // Named child boundaries keep the command's dispatch observable in a
            // controlled original-DLL comparison. The production defaults call the
            // same recovered trackers as before.
            virtual void trackPlayerTarget(int target, int user);
            virtual void trackMonsterTarget(std::uint32_t target, int user);
            virtual void applyTrackDelay(int user);
            virtual int argumentCount() const = 0;
            virtual const char *argument(std::size_t index) const = 0;
            virtual void rstrin() = 0;
            virtual TrackTargetResult findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                       std::uint32_t mask) = 0;
            virtual TrackTargetResult findAnyActionTarget(std::uint32_t room, std::uint32_t map, const char *query) = 0;
            virtual void terminateMultipleMatches(bool discard) = 0;
    };

    std::uint32_t cmd_track(PlayerRecord *player, TrackCommandRuntime &runtime);

} // namespace wccmmud
