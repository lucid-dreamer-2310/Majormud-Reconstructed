#pragma once

#include "gang_methods.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>

namespace wccmmud
{

    class GangCommandRuntime : public BufferedGameOutput
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(std::size_t index) const = 0;
            virtual void rstrin() = 0;
            // BROADGANG resolves the live imported usrnum through FUN_00416c89 after
            // rstrin; its later prf receives that borrowed pointer, including null.
            virtual const char *playerNameForUser(int user) = 0;
            virtual void formatGangPath(const char *sender, const char *message) = 0;
            virtual void displayGangMembers(const char *gangName, int viewingUser, bool onlineOnly) = 0;
            virtual void tellGang(const char *gangName) = 0;
            virtual void setHostSubstate(int user, std::int32_t substate) = 0;

            // DISBAND writes through the imported usrptr after delivery. Keep that
            // host-pointer operation separate from a user-numbered state write.
            virtual void setCurrentHostSubstate(std::int32_t substate)
            {
                setHostSubstate(currentUser(), substate);
            }

            virtual void stopFollowing(int user, int target) = 0;
            virtual void internalError(std::string_view message, int user) = 0;
    };

    class GangRankRuntime : public GangCommandRuntime, public PlayerRecords
    {
        public:
            // The native helper searches the actor's room and returns an online user
            // number, or zero when the name must be resolved from the player table.
            virtual std::uint32_t findAnyActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                      std::uint8_t &targetType) = 0;
            // PROMOTE alone brackets some ordinary exits with an append-mode MM log.
            virtual void beginPromoteLog() = 0;
            virtual void endPromoteLog() = 0;
    };

    class CreateCommandRuntime : public BufferedGameOutput, public TextPrimitives, public RoomRecords
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(std::size_t index) const = 0;
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *text) = 0;
            virtual void rstrin() = 0;
            virtual std::uint16_t today() const = 0;
    };

    std::uint32_t cmd_create(PlayerRecord *player, GangCache &gangs, RecordDatabase &database,
                             CreateCommandRuntime &runtime);

    std::uint32_t cmd_broadgang(PlayerRecord *player, GangCommandRuntime &runtime);
    std::uint32_t cmd_disband(PlayerRecord *player, GangCache &gangs, TextPrimitives &text,
                              GangCommandRuntime &runtime);
    std::uint32_t cmd_promote(PlayerRecord *player, GangCache &gangs, RecordDatabase &database, TextPrimitives &text,
                              GangRankRuntime &runtime);
    std::uint32_t cmd_demote(PlayerRecord *player, GangCache &gangs, RecordDatabase &database, TextPrimitives &text,
                             GangRankRuntime &runtime);
    // The gang lookup as a callback, so a check can answer get_gang_data; the GangCache overloads forward here.
    std::uint32_t cmd_promote(PlayerRecord *player, const std::function<GangRecord *(const char *)> &lookup,
                              RecordDatabase &database, TextPrimitives &text, GangRankRuntime &runtime);
    std::uint32_t cmd_demote(PlayerRecord *player, const std::function<GangRecord *(const char *)> &lookup,
                             RecordDatabase &database, TextPrimitives &text, GangRankRuntime &runtime);

} // namespace wccmmud
