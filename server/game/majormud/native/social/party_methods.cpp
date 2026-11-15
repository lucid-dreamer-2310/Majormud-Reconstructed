#include "party_methods.hpp"

#include "support_methods.hpp"

#include <cstdio>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto boldCyan = "\x1b[[\x1b[1m| \b \b \b]\x1b[[\x1b[36m| \b \b \b]";
        constexpr auto normalWhite = "\x1b[[\x1b[0;37m| \b \b \b \b]";
        constexpr auto brightRed = "\x1b[[\x1b[1;31m| \b \b \b \b]";
        constexpr auto clearAndBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[1;31m| \b \b \b \b]";

        bool receives_rank_message(const PlayerRecord &player, const PlayerRecord &member, int user, int memberUser)
        {
            const bool linked = member.followingUserAt6AA == player.followingUserAt6AA ||
                                member.followingUserAt6AA == user || player.followingUserAt6AA == memberUser;
            return linked && (player.followingUserAt6AA != -1 || member.followingUserAt6AA != -1);
        }

        void broadcast_rank_change(int user, const PlayerRecord &player, std::string_view movement,
                                   std::string_view confirmation, UserRankRuntime &runtime)
        {
            // Two native prf calls: the clear-line prefix, then "%s just moved ...".
            runtime.append(clearLine);
            runtime.append(std::string(player.name) + std::string(movement));
            for (const auto memberUser : player.groupMembersAt6AE)
            {
                if (memberUser == -1)
                {
                    continue;
                }
                const auto *member = runtime.get_player(memberUser);
                if (!member || receives_rank_message(player, *member, user, memberUser))
                {
                    runtime.tell_user(memberUser);
                }
            }
            runtime.append(confirmation);
            runtime.tell_user(user);
        }

        bool is_linked_party_member(const PlayerRecord &player, const PlayerRecord &member, int user, int memberUser)
        {
            const bool linked = member.followingUserAt6AA == player.followingUserAt6AA ||
                                member.followingUserAt6AA == user || memberUser == player.followingUserAt6AA;
            return linked && (player.followingUserAt6AA != -1 || member.followingUserAt6AA != -1);
        }

        void append_party_identity(const PlayerRecord &player, PartyDisplayRuntime &runtime, const char *suffix = "")
        {
            const std::string className = runtime.className(player.classId);
            char fullName[32]{};
            char classText[64]{};
            char row[96]{};
            std::snprintf(fullName, sizeof fullName, "%s %s", player.characterName.first, player.characterName.last);
            std::snprintf(classText, sizeof classText, "(%s)", className.c_str());
            std::snprintf(row, sizeof row, "  %-30.30s %-12.12s", fullName, classText);
            runtime.append(std::string(row) + suffix);
        }

        void append_party_status(const PlayerRecord &player, PartyDisplayRuntime &runtime)
        {
            const auto healthPercent = static_cast<int>(player.healthAtB0) * 100 /
                                       static_cast<int>(static_cast<std::int16_t>(player.maximumHitPoints));
            char health[16]{};
            std::snprintf(health, sizeof health, "%d", healthPercent);

            if (player.maximumMana == 0)
            {
                runtime.append("         ");
            }
            else
            {
                // Signed idiv natively: the zero-extended maximum is the divisor of the signed product.
                const auto manaPercent =
                    static_cast<int>(player.currentMana) * 100 / static_cast<int>(player.maximumMana);
                const auto *profession = runtime.get_class_data(player.classId);
                const char energyLabel = profession && profession->magicType == 5 ? 'K' : 'M';
                char mana[16]{};
                char segment[24]{};
                std::snprintf(mana, sizeof mana, "%d", manaPercent);
                std::snprintf(segment, sizeof segment, " [%c:%3.3s%%]", energyLabel, mana);
                runtime.append(segment);
            }

            const char *rank = " - Midrank";
            if (player.groupRankAt6AC == 1)
            {
                rank = " - Frontrank";
            }
            else if (player.groupRankAt6AC == 2)
            {
                rank = " - Backrank";
            }

            const char state = (player.flagsAt6F4 & 0x0400u) != 0   ? 'R'
                               : (player.flagsAt7C8 & 0x0100u) != 0 ? 'M'
                                                                    : ' ';
            const char spellState = player.spellStateAtBE != 0 ? 'P' : ' ';
            char segment[64]{};
            std::snprintf(segment, sizeof segment, " [H:%3.3s%%]%c%c%s\r", health, spellState, state, rank);
            runtime.append(segment);
        }

        void append_party_member(const PlayerRecord &member, PartyDisplayRuntime &runtime)
        {
            append_party_identity(member, runtime);
            append_party_status(member, runtime);
        }

    } // namespace

    const char *PartyDisplayRuntime::className(std::uint32_t number)
    {
        return get_class_name(number, *this);
    }

    // 0041dd96. First remove all links reachable from the user's own five slots,
    // then scan every active user to clear any asymmetric stale links.
    void remove_from_group(int user, PlayerRecords &players, GameSessions &sessions)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }
        player->groupRankAt6AC = 0;
        for (auto &memberNumber : player->groupMembersAt6AE)
        {
            if (memberNumber == -1)
            {
                continue;
            }
            auto *member = players.get_player(memberNumber);
            if (member)
            {
                bool hasOtherMember = false;
                for (auto &linked : member->groupMembersAt6AE)
                {
                    if (linked == user)
                    {
                        linked = -1;
                    }
                    else if (linked != -1)
                    {
                        hasOtherMember = true;
                    }
                }
                if (!hasOtherMember)
                {
                    member->groupRankAt6AC = 0;
                }
            }
            memberNumber = -1;
        }
        for (int candidate = 0; candidate < sessions.terminalCount(); ++candidate)
        {
            if (!is_active_game_user(candidate, sessions))
            {
                continue;
            }
            auto *other = players.get_player(candidate);
            if (!other)
            {
                continue;
            }
            for (auto &linked : other->groupMembersAt6AE)
            {
                if (linked == user)
                {
                    linked = -1;
                }
            }
        }
    }

    // 0041e077. Normal mode inserts into the first empty slot. Merge mode only
    // runs when otherUser is already present and makes every listed member aware
    // of the source and of every other listed member.
    bool add_to_group(int user, int otherUser, bool mergeExisting, PlayerRecords &players, BufferedGameOutput &output)
    {
        auto *player = players.get_player(user);
        if (otherUser == user)
        {
            return false;
        }
        if (!player)
        {
            return false;
        }

        bool alreadyPresent = false;
        for (const auto member : player->groupMembersAt6AE)
        {
            if (member == otherUser)
            {
                alreadyPresent = true;
                break;
            }
        }
        if (!alreadyPresent && !mergeExisting)
        {
            for (auto &member : player->groupMembersAt6AE)
            {
                if (member != -1)
                {
                    continue;
                }
                member = static_cast<std::int16_t>(otherUser);
                return true;
            }
        }
        if (!alreadyPresent || !mergeExisting)
        {
            return false;
        }

        for (int memberSlot = 0; memberSlot < 5; ++memberSlot)
        {
            output.tell_user(output.currentUser());
            if (player->groupMembersAt6AE[memberSlot] == -1)
            {
                continue;
            }
            add_to_group(player->groupMembersAt6AE[memberSlot], user, false, players, output);
            for (int peerSlot = 0; peerSlot < 5; ++peerSlot)
            {
                if (player->groupMembersAt6AE[peerSlot] == -1)
                {
                    continue;
                }
                add_to_group(player->groupMembersAt6AE[memberSlot], player->groupMembersAt6AE[peerSlot], false, players,
                             output);
            }
        }
        return true;
    }

    // 0041e169. Rank counts intentionally exclude the caller. Dead or inactive
    // entries are removed from the caller's five-member list during the scan.
    void change_user_rank(int user, int rank, UserRankRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        if (!player)
        {
            return;
        }

        int activeMembers = 1;
        int frontMembers = 0;
        int backMembers = 0;
        for (auto &memberUser : player->groupMembersAt6AE)
        {
            if (memberUser == -1)
            {
                continue;
            }
            const auto *member = runtime.get_player(memberUser);
            if (!member || !is_active_game_user(memberUser, runtime))
            {
                memberUser = -1;
                continue;
            }
            ++activeMembers;
            if (member->groupRankAt6AC == 1)
            {
                ++frontMembers;
            }
            else if (member->groupRankAt6AC == 2)
            {
                ++backMembers;
            }
        }

        if (activeMembers < 2)
        {
            runtime.append(clearAndBrightRed);
            runtime.append("You are not in a party at the present time.\r");
            runtime.tell_user(user);
            player->groupRankAt6AC = 0;
            return;
        }

        if (rank == 1)
        {
            player->groupRankAt6AC = 1;
            broadcast_rank_change(user, *player, " just moved to the front rank in your group.\r",
                                  "You have moved to the front ranks of your group.\r", runtime);
            return;
        }

        if (rank == 2)
        {
            if (player->followingUserAt6AA == -1)
            {
                runtime.append(clearLine);
                runtime.append("You may not enter the backrank of your own party.\r");
                runtime.tell_user(user);
                return;
            }
            if (frontMembers == 0 && player->groupRankAt6AC == 1)
            {
                runtime.append(clearLine);
                runtime.append("You are the only one in the front rank.  You may not leave.\r");
                runtime.tell_user(user);
                return;
            }
            if (frontMembers < backMembers)
            {
                runtime.append(clearLine);
                runtime.append("There would not be enough people left in the frontrank if you did that.\r");
                runtime.tell_user(user);
                return;
            }
            player->groupRankAt6AC = 2;
            broadcast_rank_change(user, *player, " just moved to the back rank in your group.\r",
                                  "You have moved to the back ranks of your group.\r", runtime);
            return;
        }

        if (frontMembers == 0 && player->groupRankAt6AC == 1)
        {
            runtime.append(clearLine);
            runtime.append("You are the only one in the front rank.  You may not leave.\r");
            runtime.tell_user(user);
            return;
        }
        if (backMembers == 0 && player->groupRankAt6AC == 2)
        {
            runtime.append(clearLine);
            runtime.append("You are the only one in the back rank.  You may not leave.\r");
            runtime.tell_user(user);
            return;
        }
        if (player->followingUserAt6AA == -1)
        {
            runtime.append(clearLine);
            runtime.append("You may not leave your current rank in your own party.\r");
            runtime.tell_user(user);
            return;
        }

        player->groupRankAt6AC = 0;
        broadcast_rank_change(user, *player, " just moved to the middle of your group.\r",
                              "You have moved to the middle ranks of your group.\r", runtime);
    }

    // 0043b569. Display the caller's following relationship, five invitation or
    // party slots, and the caller's own health/mana/rank status line.
    void display_party(int user, PartyDisplayRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        if (!player)
        {
            return;
        }

        runtime.append(clearLine);
        if (player->followingUserAt6AA != -1)
        {
            const auto *leader = runtime.get_player(player->followingUserAt6AA);
            if (!leader)
            {
                player->followingUserAt6AA = -1;
            }
            else
            {
                runtime.append(boldCyan);
                // One native prf: "You are following %s.\r".
                runtime.append("You are following " + std::string(leader->characterName.first) + ".\r");
                runtime.tell_user(user);
            }
        }

        bool noEntriesDisplayed = true;
        for (auto &memberUser : player->groupMembersAt6AE)
        {
            if (memberUser == -1)
            {
                continue;
            }
            const auto *member = runtime.get_player(memberUser);
            if (!member || !is_active_game_user(memberUser, runtime))
            {
                memberUser = -1;
                continue;
            }

            if (noEntriesDisplayed)
            {
                noEntriesDisplayed = false;
                runtime.append(normalWhite);
                runtime.append("The following people are in your travel party:\r");
            }
            if (is_linked_party_member(*player, *member, user, memberUser))
            {
                append_party_identity(*member, runtime);
                append_party_status(*member, runtime);
            }
            else
            {
                // One native prf: "  %-30.30s %-12.12s [Invited]\r".
                append_party_identity(*member, runtime, " [Invited]\r");
            }
            runtime.tell_user(user);
        }

        if (noEntriesDisplayed)
        {
            runtime.append(brightRed);
            runtime.append("You are not in a party at the present time.\r");
            runtime.tell_user(runtime.currentUser());
            player->groupRankAt6AC = 0;
        }

        append_party_member(*player, runtime);
        runtime.tell_user(user);
    }

    // 0041df6e. Partial matches are accumulated in the shared multiple-option
    // buffer, but an exact name wins immediately and clears that buffer.
    std::int32_t get_user_number(const char *query, bool exact, GameSessions &sessions, PlayerRecords &players,
                                 TextPrimitives &text, MultipleOptions &options, BufferedGameOutput &output)
    {
        if (!query)
        {
            return -1;
        }
        std::int32_t result = -1;
        std::int32_t matches = 0;
        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, sessions))
            {
                continue;
            }
            if (exact || ljnsame(query, get_player_name(user, players), text) == 0)
            {
                if (text.sameas(query, get_player_name(user, players)) == 0)
                {
                    continue;
                }
            }

            add_multiple_option(get_player_name(user, players), options, output);
            ++matches;
            const auto *finalName = get_player_name(user, players);
            result = user;
            if (text.sameas(query, finalName) != 0)
            {
                output.clrprf();
                return user;
            }
        }
        if (matches > 1)
        {
            return -2;
        }
        output.clrprf();
        return result;
    }

} // namespace wccmmud
