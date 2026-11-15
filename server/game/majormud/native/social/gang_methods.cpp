#include "gang_methods.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iomanip>
#include <iterator>
#include <new>
#include <sstream>
#include <string_view>
#include <utility>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearCyan = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                   "\x1b[[\x1b[0;33m| \b \b \b \b]";
        constexpr auto white = "\x1b[[\x1b[37m| \b \b \b]";
        constexpr auto red = "\x1b[[\x1b[31m| \b \b \b]";
        constexpr auto green = "\x1b[[\x1b[32m| \b \b \b]";
        constexpr auto magenta = "\x1b[[\x1b[35m| \b \b \b]";
        constexpr auto yellow = "\x1b[[\x1b[33m| \b \b \b]";
        constexpr auto darkSeparator = "\x1b[[\x1b[1;30m| \b \b \b \b]";
        constexpr auto normal = "\x1b[[\x1b[0m| \b \b \b]";

        std::string bounded(const char *text, std::size_t maximum)
        {
            const auto *end = std::find(text, text + maximum, '\0');
            return {text, static_cast<std::size_t>(end - text)};
        }

        std::string left_field(std::string value, std::size_t width)
        {
            if (value.size() > width)
            {
                value.resize(width);
            }
            value.append(width - value.size(), ' ');
            return value;
        }

        std::string right_field(std::string text, std::size_t width)
        {
            if (text.size() > width)
            {
                text.resize(width);
            }
            if (text.size() < width)
            {
                text.insert(0, width - text.size(), ' ');
            }
            return text;
        }

        bool show_experience(const GangDisplayRuntime &runtime)
        {
            return runtime.currentUserIsSysop() || runtime.forceExperienceColumn();
        }

    } // namespace

    // 0043423b.
    void display_top_gang_header(GangDisplayRuntime &runtime)
    {
        runtime.append(clearCyan);
        runtime.append(std::string("Top Gangs of the Realm\r") + white + "-=-==-=-=-=-=-=-=-=-=-\r\r");
        runtime.append(std::string(red) + "Rank " + green + left_field("Gangname", 19) + " " + magenta +
                       left_field("Leader", 11) + " " + yellow + "Members " + green + "Created");
        if (show_experience(runtime))
        {
            runtime.append(std::string("      ") + yellow + "Exp");
        }
        runtime.append("\r");
        runtime.append(darkSeparator);
        runtime.append("=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-\r");
        runtime.append(normal);
    }

    // 00434314.
    void display_a_top_gang(const GangRecord *gang, int rank, GangDisplayRuntime &runtime)
    {
        if (!gang)
        {
            return;
        }
        // 0043432e calls NCEDAT before SPR/PRF append any of this row.
        const auto created = runtime.formatPackedDate(gang->dateCreated);
        // MOVSX at 0043433c; the decimal string is then limited by %4.4s.
        const auto members =
            gang->members < 0x8000u ? std::int32_t(gang->members) : std::int32_t(gang->members) - 0x10000;
        const auto memberText = runtime.formatSignedGangNumber(members);
        const auto rankText = runtime.formatSignedGangNumber(rank);
        runtime.append(std::string(red) + right_field(rankText, 3) + ". " + green +
                       left_field(bounded(gang->displayName, sizeof gang->displayName), 19) + " " + magenta +
                       left_field(bounded(gang->leader, sizeof gang->leader), 11) + " " + yellow +
                       right_field(memberText, 4) + "    " + green + created);

        if (show_experience(runtime))
        {
            const auto experience = runtime.formatUnsignedGangNumber(gang->experience);
            runtime.append(std::string("    ") + yellow + experience);
            if ((gang->flagsAt50 & 0x08u) != 0)
            {
                const auto times = static_cast<std::uint16_t>(gang->rollTimes);
                if (times != 0)
                {
                    runtime.append("\r" + std::string(58, ' ') + "(" +
                                   std::to_string(static_cast<std::uint32_t>(times) + 1) + " times)");
                }
                const auto rollover = runtime.formatUnsignedGangNumber(gang->rollover);
                runtime.append("\r" + std::string(58, ' ') + "+" + rollover);
            }
        }
        runtime.append("\r");
        runtime.tell_user(runtime.currentUser());
    }

    // 004339dc.
    void display_top_gangs(int requested, GangCache &gangs, GangDisplayRuntime &runtime)
    {
        const bool cacheAvailable = runtime.gangCacheAvailable();
        if (!cacheAvailable)
        {
            runtime.reportGangSaveError();
        }
        gangs.visit_top_gangs(
            requested,
            [&](const GangRecord &gang, int rank)
            {
                if (rank == 1)
                {
                    display_top_gang_header(runtime);
                }
                display_a_top_gang(&gang, rank, runtime);
            },
            [&]
            {
                runtime.append("There are no gangs currently established!\r");
                runtime.tell_user(runtime.currentUser());
            },
            cacheAvailable);
    }

    // 0043bf6f. Lieutenants are emitted in a complete first pass, followed by a
    // second complete pass for ordinary members, preserving native terminal order.
    void display_online_gang_members(const char *gangName, int viewingUser, GangCache &gangs, TextPrimitives &text,
                                     OnlineGangDisplayRuntime &runtime)
    {
        display_online_gang_members(
            gangName, viewingUser, [&](const char *name) { return gangs.get_gang_data(name); }, text, runtime);
    }

    void display_online_gang_members(const char *gangName, int viewingUser,
                                     const std::function<GangRecord *(const char *)> &lookup, TextPrimitives &text,
                                     OnlineGangDisplayRuntime &runtime)
    {
        // The name pointer reaches the lookup unchecked, as it reaches get_gang_data natively.
        auto *gang = lookup(gangName);
        if (!gang)
        {
            return;
        }

        runtime.append(bounded(gang->displayName, sizeof gang->displayName) + " members (online)\r");
        runtime.tell_user(viewingUser);

        const int leaderUser = runtime.getUserNumber(gang->leader, true);
        std::string leaderName = bounded(gang->leader, sizeof gang->leader);
        if (leaderUser >= 0)
        {
            if (const auto *leader = runtime.get_player(leaderUser))
            {
                leaderName = bounded(leader->name, 11) + " " + bounded(leader->name + 11, 19);
            }
            runtime.append(left_field(leaderName, 29) + "  [Leader]\r");
        }
        else
        {
            runtime.append(left_field(leaderName, 29) + "  [Leader - Offline]\r");
        }
        runtime.tell_user(viewingUser);

        const auto appendMembers = [&](bool lieutenants)
        {
            for (int user = 0; user < runtime.terminalCount(); ++user)
            {
                if (!is_active_game_user(user, runtime))
                {
                    continue;
                }
                const auto *player = runtime.get_player(user);
                if (!player || text.sameas(player->gangNameAt6C8, gang->displayName) == 0 ||
                    text.sameas(player->name, gang->leader) != 0 ||
                    (((player->flagsAt7D4 & 0x0100U) != 0) != lieutenants))
                {
                    continue;
                }
                runtime.append(left_field(bounded(player->name, 11) + " " + bounded(player->name + 11, 19), 29) +
                               (lieutenants ? "  [Lieutenant]\r" : "\r"));
                runtime.tell_user(viewingUser);
            }
        };
        appendMembers(true);
        appendMembers(false);
        runtime.prfPrompt(viewingUser);
        runtime.tell_user(viewingUser);
    }

    void GangMemberReportStore::setReportBlock()
    {
        reportSavedAbsolute_ = 0;
        reportCurrentAbsolute_ = 0;
    }

    bool GangMemberReportStore::acquireFirstReport(PlayerRecord &record)
    {
        std::uint32_t absolute = 0;
        const bool found = firstByReportKey(record, absolute);
        if (found)
        {
            reportCurrentAbsolute_ = absolute;
        }
        return found;
    }

    bool GangMemberReportStore::acquireReportAbsolute(std::uint32_t previousAbsolute, PlayerRecord &)
    {
        reportSavedAbsolute_ = previousAbsolute;
        // The host ordinal projection has no independent lock-failure state.
        return previousAbsolute != 0;
    }

    bool GangMemberReportStore::advanceReport(PlayerRecord &record)
    {
        std::uint32_t absolute = 0;
        const bool found = nextAfterAbsolute(reportSavedAbsolute_, record, absolute);
        if (found)
        {
            reportCurrentAbsolute_ = absolute;
        }
        return found;
    }

    std::uint32_t GangMemberReportStore::reportAbsoluteOnKey(int, int)
    {
        return reportCurrentAbsolute_;
    }

    void GangMemberReportStore::lockReportAbsolute(PlayerRecord &, std::uint32_t)
    {
        // The in-memory PlayerStore already returned the selected record.
    }

    std::uint32_t GangMemberReportStore::reportAbsolute()
    {
        return reportCurrentAbsolute_;
    }

    void GangMemberReportStore::restoreReportBlock()
    {
    }

    GangRecord *GangMemberReportRuntime::resolveGang(const char *name, GangCache &gangs)
    {
        return gangs.get_gang_data(name);
    }

    std::string GangMemberReportRuntime::sprGangMember(std::string formatted)
    {
        return formatted;
    }

    void GangMemberReportRuntime::copyGangName(char *destination, const char *source)
    {
        std::strcpy(destination, source);
    }

    void GangMemberReportRuntime::setCurrentHostSubstate(std::int32_t substate)
    {
        setHostSubstate(currentUser(), substate);
    }

    void GangMemberReportRuntime::displayNextGangMember(GangCache &gangs, TextPrimitives &text,
                                                        GangMemberReportStore &store)
    {
        display_next_gang_member(currentUser(), gangs, text, store, *this);
    }

    // 0043c145.
    void display_gang_members(const char *gangName, int viewingUser, GangCache &gangs, TextPrimitives &text,
                              GangMemberReportStore &store, GangMemberReportRuntime &runtime)
    {
        auto *gang = runtime.resolveGang(gangName, gangs);
        if (!gang)
        {
            return;
        }

        runtime.append(bounded(gang->displayName, sizeof gang->displayName) + " members (" +
                       std::to_string(static_cast<std::int16_t>(gang->members)) + ")\r");
        if ((gang->flagsAt50 & 0x01U) != 0)
        {
            runtime.append("This gang has been disbanded.\r");
        }
        runtime.tell_user(viewingUser);

        const int leaderUser = runtime.getUserNumber(gang->leader, true);
        if (leaderUser < 0)
        {
            runtime.append(left_field(bounded(gang->leader, sizeof gang->leader), 29) + "          [Leader]\r");
        }
        else if (const auto *leader = runtime.get_player(leaderUser))
        {
            const std::string formatted =
                runtime.sprGangMember(bounded(leader->name, 11) + " " + bounded(leader->name + 11, 19));
            runtime.append(left_field(formatted, 29) + " - Online [Leader]\r");
        }
        else
        {
            runtime.append(left_field(bounded(gang->leader, sizeof gang->leader), 29) + " - Online [Leader]\r");
        }
        runtime.tell_user(viewingUser);

        runtime.gangMemberReportState(runtime.currentUser()).displayedMembersAt08 = 1;
        runtime.gangMemberReportState(runtime.currentUser()).expectedMembersAt04 =
            static_cast<std::int16_t>(gang->members);
        runtime.gangMemberReportState(runtime.currentUser()).flagsAt00 |= 0x04U;
        runtime.gangMemberReportState(runtime.currentUser()).absolutePositionAt14 = 0;
        runtime.copyGangName(runtime.gangMemberReportState(runtime.currentUser()).gangNameAt18, gang->displayName);
        runtime.setCurrentHostSubstate(0x83);
        runtime.displayNextGangMember(gangs, text, store);
    }

    // 0043c2a2 (FUN_0043c2a2). Each poll examines at most one player record.
    void display_next_gang_member(int user, GangCache &gangs, TextPrimitives &text, GangMemberReportStore &store,
                                  GangMemberReportRuntime &runtime)
    {
        (void)user; // The native no-argument root reads imported usrnum at each use.
        PlayerRecord player{};
        store.setReportBlock();
        bool found = false;
        if (runtime.gangMemberReportState(runtime.currentUser()).absolutePositionAt14 == 0)
        {
            found = store.acquireFirstReport(player);
        }
        else
        {
            const std::uint32_t previous = runtime.gangMemberReportState(runtime.currentUser()).absolutePositionAt14;
            if (store.acquireReportAbsolute(previous, player))
            {
                found = store.advanceReport(player);
                if (found)
                {
                    const std::uint32_t absolute = store.reportAbsoluteOnKey(2, 0);
                    store.lockReportAbsolute(player, absolute);
                }
            }
        }
        if (found)
        {
            const std::uint32_t absolute = store.reportAbsolute();
            runtime.gangMemberReportState(runtime.currentUser()).absolutePositionAt14 = absolute;
            if (text.sameas(player.gangNameAt6C8, runtime.gangMemberReportState(runtime.currentUser()).gangNameAt18) !=
                0)
            {
                auto *gang =
                    runtime.resolveGang(runtime.gangMemberReportState(runtime.currentUser()).gangNameAt18, gangs);
                if (!gang)
                {
                    return;
                }
                if (text.sameas(player.name, gang->leader) == 0)
                {
                    auto &displayed = runtime.gangMemberReportState(runtime.currentUser()).displayedMembersAt08;
                    std::uint32_t bits = static_cast<std::uint32_t>(displayed.get());
                    ++bits;
                    std::int32_t wrapped;
                    std::memcpy(&wrapped, &bits, sizeof wrapped);
                    displayed = wrapped;
                    runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
                    const bool online = runtime.getUserNumber(player.name, true) != -1;
                    // 0043c3eb checks online status before formatting the name.
                    // get_user_number clears prf for zero or one exact match, so
                    // the progress marker above is normally discarded natively.
                    const std::string formatted =
                        runtime.sprGangMember(bounded(player.name, 11) + " " + bounded(player.name + 11, 19));
                    runtime.append(left_field(formatted, 29) + (online ? " - Online " : " "));
                    runtime.append((player.flagsAt7D4 & 0x0100U) != 0 ? "[Lieutenant]\r" : "\r");
                    runtime.tell_user(runtime.currentUser());
                }
            }
        }

        bool complete = !found;
        if (found)
        {
            const std::int32_t displayed = runtime.gangMemberReportState(runtime.currentUser()).displayedMembersAt08;
            const std::int32_t expected = runtime.gangMemberReportState(runtime.currentUser()).expectedMembersAt04;
            complete = displayed >= expected;
        }
        if (complete)
        {
            runtime.gangMemberReportState(runtime.currentUser()).flagsAt00 &= ~0x04U;
            runtime.setCurrentHostSubstate(0x82);
            runtime.prfPrompt(runtime.currentUser());
            runtime.tell_user(runtime.currentUser());
        }
        store.restoreReportBlock();
    }

    bool GangInvitationList::contains(int user, const char *gangName, TextPrimitives &text, std::size_t maximumExamined,
                                      bool requestedNameFirst) const
    {
        if (!gangName && !requestedNameFirst)
        {
            return false;
        }
        std::size_t examined = 0;
        for (const auto &invitation : entries_)
        {
            // The native duplicate walk examines at most 1001 nodes; join_gang
            // supplies its separate 1000-node limit.
            if (examined++ >= maximumExamined)
            {
                break;
            }
            if (invitation.user == user &&
                (requestedNameFirst ? text.sameas(gangName, invitation.gangName.c_str())
                                    : text.sameas(invitation.gangName.c_str(), gangName)) != 0)
            {
                return true;
            }
        }
        return false;
    }

    void GangInvitationList::append(int user, const char *gangName)
    {
        std::string bounded = gangName ? gangName : "";
        if (bounded.size() > 19)
        {
            bounded.resize(19);
        }
        // Native allocation precedes the walk. Do not strand an existing suffix
        // if allocation of the incoming semantic node fails.
        std::list<GangInvitation> incoming;
        incoming.push_back({user, std::move(bounded)});
        appendPrepared(incoming, gangName, nullptr);
    }

    bool GangInvitationList::appendUnique(int user, const char *gangName, TextPrimitives &text)
    {
        std::list<GangInvitation> incoming;
        try
        {
            // Allocate before comparing any existing invitation, like ALCZER.
            incoming.emplace_back();
            incoming.back().user = user;
            auto &name = incoming.back().gangName;
            for (std::size_t i = 0; i < 19 && gangName[i] != '\0'; ++i)
            {
                name += gangName[i];
            }
        }
        catch (const std::bad_alloc &)
        {
            return false;
        }
        return appendPrepared(incoming, gangName, &text);
    }

    bool GangInvitationList::appendPrepared(std::list<GangInvitation> &incoming, const char *gangName,
                                            TextPrimitives *text)
    {
        if (!entries_.empty())
        {
            auto cursor = entries_.begin();
            std::advance(cursor, tailPosition_);
            const auto duplicate = [&] {
                return text && cursor->user == incoming.front().user &&
                       text->sameas(cursor->gangName.c_str(), gangName) != 0;
            };
            for (int visited = 0; std::next(cursor) != entries_.end() && visited < 1000; ++visited)
            {
                if (duplicate())
                {
                    return false;
                }
                ++cursor;
            }
            if (duplicate())
            {
                return false;
            }
            // Native invite_to_gang links here even if the capped walk has not
            // reached the physical tail, stranding the remaining suffix.
            orphaned_.splice(orphaned_.end(), entries_, std::next(cursor), entries_.end());
        }
        entries_.splice(entries_.end(), incoming);
        tailPosition_ = entries_.size() - 1;
        return true;
    }

    void GangInvitationList::clearMatches(int user, const char *gangName, TextPrimitives &text)
    {
        const auto matches = [&](const GangInvitation &invitation)
        { return invitation.user == user && (!gangName || text.sameas(gangName, invitation.gangName.c_str()) != 0); };

        std::size_t removedFromHead = 0;
        while (!entries_.empty() && removedFromHead < 1000 && matches(entries_.front()))
        {
            entries_.pop_front();
            ++removedFromHead;
        }
        if (entries_.empty())
        {
            tailPosition_ = 0;
            return;
        }

        auto current = std::next(entries_.begin());
        std::size_t examined = 0;
        std::size_t previousPosition = 0;
        while (current != entries_.end() && examined < 1000)
        {
            ++examined;
            if (matches(*current))
            {
                current = entries_.erase(current);
            }
            else
            {
                ++current;
                ++previousPosition;
            }
        }
        tailPosition_ = previousPosition;
    }

    // 0044fa7c. Loading the gang is an existence test; the returned record is not
    // otherwise used. A duplicate user/name pair is silently rejected.
    bool invite_to_gang(int user, const char *gangName, GangCache &gangs, GangInvitationList &invitations,
                        TextPrimitives &text)
    {
        if (!gangs.get_gang_data(gangName))
        {
            return false;
        }
        return invitations.appendUnique(user, gangName, text);
    }

    // 0044fb55. A null name removes every invitation for this user.
    void clear_gang_invitations(int user, const char *gangName, GangInvitationList &invitations, TextPrimitives &text)
    {
        invitations.clearMatches(user, gangName, text);
    }

    // 0044fc2f. The leader leaving marks the gang deleted and detaches every
    // active member whose stored name matches the gang's display name.
    bool remove_from_gang(int user, const char *gangName, PlayerRecords &players, GangCache &gangs,
                          GangInvitationList &invitations, GameSessions &sessions, TextPrimitives &text)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return false;
        }
        clear_gang_invitations(user, gangName, invitations, text);
        if (text.sameas(player->gangNameAt6C8, gangName) == 0)
        {
            return false;
        }
        auto *gang = gangs.get_gang_data(player->gangNameAt6C8);
        if (!gang)
        {
            return false;
        }

        player->gangNameAt6C8[0] = '\0';
        player->flagsAt7D4 &= static_cast<std::uint16_t>(~0x0100u);
        --gang->members;
        gang->dirty = 1;

        if (text.sameas(player->name, gang->leader) != 0)
        {
            gang->flagsAt50 |= 1u;
            for (int terminal = 0; terminal < sessions.terminalCount(); ++terminal)
            {
                if (!is_active_game_user(terminal, sessions))
                {
                    continue;
                }
                auto *member = players.get_player(terminal);
                if (!member || member->gangNameAt6C8[0] == '\0' ||
                    text.sameas(member->gangNameAt6C8, gang->displayName) == 0)
                {
                    continue;
                }
                --gang->members;
                member->gangNameAt6C8[0] = '\0';
                member->flagsAt7D4 &= static_cast<std::uint16_t>(~0x0100u);
            }
        }
        return true;
    }

    // 0044fef8. The native loop stops at the first matching invitation and always
    // saves and clears this user's invitations after a valid gang/player lookup.
    void join_gang(int user, const char *gangName, PlayerRecords &players, GangCache &gangs,
                   GangInvitationList &invitations, TextPrimitives &text, GangMembershipRuntime &runtime)
    {
        auto *gang = gangs.get_gang_data(gangName);
        auto *player = players.get_player(user);
        if (!gang || !player)
        {
            runtime.append("That gang doesn't exist!\r");
            runtime.tell_user(user);
            return;
        }

        if (invitations.contains(user, gangName, text, 1000, true))
        {
            ++gang->members;
            gang->dirty = 1;
            // 0044ff92 copies through NUL and leaves the old bytes after it.
            // Use the owning record storage to preserve native cross-field copies.
            std::strcpy(reinterpret_cast<char *>(player) + offsetof(PlayerRecord, gangNameAt6C8),
                        reinterpret_cast<const char *>(gang) + offsetof(GangRecord, displayName));
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                           "\x1b[[\x1b[1;34m| \b \b \b \b]");
            runtime.append("You have joined the gang ");
            runtime.append(gang->displayName);
            runtime.append(".\r");
            runtime.tell_user(user);
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                           "\x1b[[\x1b[1;34m| \b \b \b \b]");
            runtime.append(player->name);
            runtime.append(" just joined your gang.\r");
            runtime.tellGang(player->gangNameAt6C8);
        }
        else
        {
            runtime.append("You have not been invited to join that gang!\r");
            runtime.tell_user(user);
        }
        runtime.savePlayer(user);
        clear_gang_invitations(user, nullptr, invitations, text);
    }

    // 0044fd25. This is the stored-player counterpart of remove_from_gang. The
    // three Btrieve operations and the in-place capitalization retry are retained;
    // the store owns the low-level selected-block and upsert mechanics.
    bool remove_offline_user_from_gang(char *playerName, const char *gangName, OfflineGangPlayerStore &players,
                                       GangCache &gangs, TextPrimitives &text)
    {
        return remove_offline_user_from_gang(
            playerName, gangName, players, [&](const char *name) { return gangs.get_gang_data(name); }, text);
    }

    bool remove_offline_user_from_gang(char *playerName, const char *gangName, OfflineGangPlayerStore &players,
                                       const std::function<GangRecord *(const char *)> &lookup, TextPrimitives &text)
    {
        if (!playerName || !gangName)
        {
            return false;
        }

        playerName[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(playerName[0])));
        PlayerRecord player{};
        bool found = players.acquireByCharacterName(player, playerName, 5);
        if (!found)
        {
            for (auto *cursor = playerName; *cursor != '\0'; ++cursor)
            {
                *cursor = static_cast<char>(std::tolower(static_cast<unsigned char>(*cursor)));
            }
            playerName[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(playerName[0])));

            found = players.acquireByCharacterName(player, playerName, 9);
            if (!found || text.sameas(player.name, playerName) == 0)
            {
                found = players.acquireByCharacterName(player, playerName, 11);
                if (found && text.sameas(player.name, playerName) == 0)
                {
                    found = false;
                }
            }
        }
        if (!found || text.sameas(player.gangNameAt6C8, gangName) == 0)
        {
            return false;
        }

        auto *gang = lookup(player.gangNameAt6C8);
        if (!gang)
        {
            return false;
        }
        player.gangNameAt6C8[0] = '\0';
        player.flagsAt7D4 &= static_cast<std::uint16_t>(~0x0100u);
        --gang->members;
        gang->dirty = 1;
        players.saveOfflineGangChange(player);
        return true;
    }

} // namespace wccmmud
