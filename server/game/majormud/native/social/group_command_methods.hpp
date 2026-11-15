#pragma once

#include "following_methods.hpp"
#include "gang_methods.hpp"

namespace wccmmud
{

    class GroupCommandRuntime : public FollowingRuntime, public TextPrimitives
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            virtual const char *input() const = 0;
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                   std::int32_t &targetType, std::uint32_t &auxiliary,
                                                   std::int32_t &ordinal, std::uint32_t flags) = 0;
            // These consume the message already accumulated in the shared buffer.
            virtual void tellGroup(std::uint8_t group, int excludedUser) = 0;
            virtual void tellRoom(std::uint32_t map, std::uint32_t room, int excludedUser) = 0;
            virtual void savePlayer(int user) = 0;
            virtual void clearGroupMessageState(int user) = 0;
            virtual bool profanityFilterEnabled() const = 0;
            virtual bool containsProfanity(const char *text) = 0;
    };

    bool cmd_follow(PlayerRecord *player, MultipleOptions &options, GroupCommandRuntime &runtime);
    bool cmd_join(PlayerRecord *player, MultipleOptions &options, GangCache &gangs, GangInvitationList &invitations,
                  GangMembershipRuntime &membership, GroupCommandRuntime &runtime);
    bool cmd_leave(PlayerRecord *player, GangCache &gangs, GangInvitationList &invitations,
                   GroupCommandRuntime &runtime);
    bool cmd_broadcast(PlayerRecord *player, GroupCommandRuntime &runtime);

    class InviteCommandRuntime : public BufferedGameOutput, public PlayerRecords, public TextPrimitives
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                   std::int32_t &targetType, std::uint32_t &auxiliary,
                                                   std::int32_t &ordinal, std::uint32_t flags) = 0;
            virtual std::uint32_t findAnyActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                      std::int32_t &targetType) = 0;
            virtual bool isUserForgotten(int recipient, int sender) = 0;
            virtual void setPartyInviterName(int user, const char *inviterName) = 0;
            virtual void prfPrompt(int user) = 0;
    };

    std::uint32_t cmd_invite(PlayerRecord *player, MultipleOptions &options, GangCache &gangs,
                             GangInvitationList &invitations, InviteCommandRuntime &runtime);

    class UninviteCommandRuntime : public FollowingRuntime, public TextPrimitives, public OfflineGangPlayerStore
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual char *mutableArgument(int index) = 0;
            virtual void rstrin() = 0;
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                   std::int32_t &targetType, std::uint32_t &auxiliary,
                                                   std::int32_t &ordinal, std::uint32_t flags) = 0;
            virtual std::uint32_t findAnyActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                      std::int32_t &targetType) = 0;
    };

    std::uint32_t cmd_uninvite(PlayerRecord *player, MultipleOptions &options, GangCache &gangs,
                               GangInvitationList &invitations, UninviteCommandRuntime &runtime);

} // namespace wccmmud
