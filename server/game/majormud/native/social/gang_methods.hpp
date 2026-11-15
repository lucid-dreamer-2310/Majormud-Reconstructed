#pragma once

#include "auxiliary_caches.hpp"
#include "command_methods.hpp"
#include "native_scalar.hpp"

#include <cstdint>
#include <functional>
#include <list>
#include <string>

namespace wccmmud
{

    class GangDisplayRuntime : public BufferedGameOutput
    {
        public:
            virtual bool currentUserIsSysop() const = 0;
            virtual bool forceExperienceColumn() const = 0;
            virtual std::string formatPackedDate(std::uint16_t date) = 0;

            // DAT_004820E8 is the native cache pointer. The ordinary host always
            // constructs GangCache; controlled roots can expose its null branch.
            virtual bool gangCacheAvailable() const
            {
                return true;
            }

            virtual void reportGangSaveError()
            {
            }

            // The stock row calls SPR twice with signed %d, then for experience and
            // rollover with unsigned %lu, before their respective PRF calls.
            virtual std::string formatSignedGangNumber(std::int32_t value)
            {
                return std::to_string(value);
            }

            virtual std::string formatUnsignedGangNumber(std::uint32_t value)
            {
                return std::to_string(value);
            }
    };

    void display_top_gang_header(GangDisplayRuntime &runtime);
    void display_a_top_gang(const GangRecord *gang, int rank, GangDisplayRuntime &runtime);
    void display_top_gangs(int requested, GangCache &gangs, GangDisplayRuntime &runtime);

    class OnlineGangDisplayRuntime : public GameSessions, public PlayerRecords, public BufferedGameOutput
    {
        public:
            virtual int getUserNumber(const char *name, bool activeOnly) = 0;
            virtual void prfPrompt(int user) = 0;
    };

    void display_online_gang_members(const char *gangName, int viewingUser, GangCache &gangs, TextPrimitives &text,
                                     OnlineGangDisplayRuntime &runtime);
    // The gang lookup receives the name pointer unchecked, as get_gang_data does natively.
    void display_online_gang_members(const char *gangName, int viewingUser,
                                     const std::function<GangRecord *(const char *)> &lookup, TextPrimitives &text,
                                     OnlineGangDisplayRuntime &runtime);

    struct GangMemberReportState
    {
            NativeScalar<std::uint32_t> flagsAt00 = 0;
            NativeScalar<std::int32_t> expectedMembersAt04 = 0;
            NativeScalar<std::int32_t> displayedMembersAt08 = 0;
            NativeScalar<std::uint32_t> absolutePositionAt14 = 0;
            char gangNameAt18[20]{};
    };

    class GangMemberReportStore
    {
        public:
            virtual ~GangMemberReportStore() = default;
            virtual bool firstByReportKey(PlayerRecord &record, std::uint32_t &absolutePosition) = 0;
            virtual bool nextAfterAbsolute(std::uint32_t previousAbsolute, PlayerRecord &record,
                                           std::uint32_t &absolutePosition) = 0;
            // The original root observes these distinct imported DFA boundaries.
            // Default host adapters project their existing ordinal iterator onto them.
            virtual void setReportBlock();
            virtual bool acquireFirstReport(PlayerRecord &record);
            virtual bool acquireReportAbsolute(std::uint32_t previousAbsolute, PlayerRecord &record);
            virtual bool advanceReport(PlayerRecord &record);
            virtual std::uint32_t reportAbsoluteOnKey(int key, int flags);
            virtual void lockReportAbsolute(PlayerRecord &record, std::uint32_t absolute);
            virtual std::uint32_t reportAbsolute();
            virtual void restoreReportBlock();

        private:
            std::uint32_t reportSavedAbsolute_ = 0;
            std::uint32_t reportCurrentAbsolute_ = 0;
    };

    class GangMemberReportRuntime : public PlayerRecords, public BufferedGameOutput
    {
        public:
            virtual GangRecord *resolveGang(const char *name, GangCache &gangs);
            virtual GangMemberReportState &gangMemberReportState(int user) = 0;
            virtual int getUserNumber(const char *name, bool activeOnly) = 0;
            virtual void setHostSubstate(int user, std::int32_t substate) = 0;
            virtual void prfPrompt(int user) = 0;
            // Imported SPR/STRCPY and no-argument child boundaries of 0043C145.
            virtual std::string sprGangMember(std::string formatted);
            virtual void copyGangName(char *destination, const char *source);
            virtual void setCurrentHostSubstate(std::int32_t substate);
            virtual void displayNextGangMember(GangCache &gangs, TextPrimitives &text, GangMemberReportStore &store);
    };

    void display_gang_members(const char *gangName, int viewingUser, GangCache &gangs, TextPrimitives &text,
                              GangMemberReportStore &store, GangMemberReportRuntime &runtime);
    void display_next_gang_member(int user, GangCache &gangs, TextPrimitives &text, GangMemberReportStore &store,
                                  GangMemberReportRuntime &runtime);

    // Owned form of the DLL's 0x1c-byte invitation nodes: user, a 19-character
    // gang name, and a next pointer. Entries retain insertion order.
    struct GangInvitation
    {
            int user = -1;
            std::string gangName;
    };

    class GangInvitationList
    {
            friend struct GangInvitationTestAccess;

        public:
            bool contains(int user, const char *gangName, TextPrimitives &text, std::size_t maximumExamined = 1001,
                          bool requestedNameFirst = false) const;
            void append(int user, const char *gangName);
            bool appendUnique(int user, const char *gangName, TextPrimitives &text);
            void clearMatches(int user, const char *gangName, TextPrimitives &text);

        private:
            bool appendPrepared(std::list<GangInvitation> &incoming, const char *gangName, TextPrimitives *text);
            std::list<GangInvitation> entries_;
            // Native 00488578 can name a middle node after a capped clear walk.
            std::size_t tailPosition_ = 0; // ignored when entries_ is empty
            // The native bounded append can strand an unfreed suffix. Retain its
            // semantic nodes until this list's lifetime ends rather than free them.
            std::list<GangInvitation> orphaned_;
    };

    bool invite_to_gang(int user, const char *gangName, GangCache &gangs, GangInvitationList &invitations,
                        TextPrimitives &text);
    void clear_gang_invitations(int user, const char *gangName, GangInvitationList &invitations, TextPrimitives &text);

    bool remove_from_gang(int user, const char *gangName, PlayerRecords &players, GangCache &gangs,
                          GangInvitationList &invitations, GameSessions &sessions, TextPrimitives &text);

    class GangMembershipRuntime : public BufferedGameOutput
    {
        public:
            virtual void savePlayer(int user) = 0;
            // Semantic boundary for the already reconstructed tell_gang scan.
            virtual void tellGang(const char *gangName) = 0;
    };

    void join_gang(int user, const char *gangName, PlayerRecords &players, GangCache &gangs,
                   GangInvitationList &invitations, TextPrimitives &text, GangMembershipRuntime &runtime);

    class OfflineGangPlayerStore
    {
        public:
            virtual ~OfflineGangPlayerStore() = default;
            // Operation is the original Btrieve acquire operation: 5, 9, or 11.
            virtual bool acquireByCharacterName(PlayerRecord &player, const char *name, std::int32_t operation) = 0;
            // Performs the native query-0x37 insert-or-absolute-lock/update sequence
            // and reports its two fixed internal-error messages on failure.
            virtual void saveOfflineGangChange(PlayerRecord &player) = 0;
    };

    bool remove_offline_user_from_gang(char *playerName, const char *gangName, OfflineGangPlayerStore &players,
                                       GangCache &gangs, TextPrimitives &text);
    bool remove_offline_user_from_gang(char *playerName, const char *gangName, OfflineGangPlayerStore &players,
                                       const std::function<GangRecord *(const char *)> &lookup, TextPrimitives &text);

} // namespace wccmmud
