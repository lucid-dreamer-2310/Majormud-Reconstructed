#include "group_command_methods.hpp"

#include "party_methods.hpp"
#include "player_methods.hpp"
#include "support_methods.hpp"

#include <cstdlib>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto clearBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                        "\x1b[[\x1b[1;31m| \b \b \b \b]";
        constexpr auto clearBrightRedOnBlack = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                               "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto clearBlue = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                   "\x1b[[\x1b[1;34m| \b \b \b \b]";
        constexpr auto clearBoldBlue = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                       "\x1b[[\x1b[1m| \b \b \b]"
                                       "\x1b[[\x1b[34m| \b \b \b]";
        constexpr auto clearRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                  "\x1b[[\x1b[0;31m| \b \b \b \b]";
        constexpr auto normalWhiteOnBlack = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto clearWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                    "\x1b[[\x1b[0;37m| \b \b \b \b]";

        void appendChannelEvent(const char *action, GroupCommandRuntime &runtime)
        {
            runtime.append(clearLine);
            const auto group = get_group_id(runtime.currentUser(), runtime);
            const auto *name = get_player_name(runtime.currentUser(), runtime);
            if (name)
            {
                runtime.append(name);
            }
            runtime.append(action);
            runtime.append(std::to_string(group));
            runtime.append(")\r");
        }

    } // namespace

    // 00453f38. JOIN with a non-channel target delegates here, so FOLLOW and
    // JOIN {name} share exactly the same invitation and party-merge behavior.
    bool cmd_follow(PlayerRecord *player, MultipleOptions &options, GroupCommandRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);

        if (runtime.argumentCount() == 1)
        {
            if (player->followingUserAt6AA == -1)
            {
                runtime.append(brightRed);
                runtime.append("Syntax: FOLLOW {user/monster}\r");
                runtime.tell_user(runtime.currentUser());
            }
            else
            {
                stop_following(player->followingUserAt6AA, runtime.currentUser(), runtime);
            }
            return true;
        }

        runtime.rstrin();
        std::int32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        std::int32_t ordinal = 0;
        const auto target = runtime.findActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1),
                                                     targetType, auxiliary, ordinal, 0x83);
        if ((targetType & 0x20) != 0)
        {
            terminate_multiple_matches(0, options, runtime);
            return true;
        }
        terminate_multiple_matches(1, options, runtime);

        switch (targetType)
        {
        case 1:
        {
            if (target == static_cast<std::uint32_t>(runtime.currentUser()))
            {
                runtime.append(clearBrightRed);
                runtime.append("Why would you follow yourself?\r");
                runtime.tell_user(runtime.currentUser());
                break;
            }
            for (auto &member : player->groupMembersAt6AE)
            {
                if (member != -1 && static_cast<std::int32_t>(member) != static_cast<std::int32_t>(target))
                {
                    member = -1;
                }
            }
            if (!add_to_group(static_cast<int>(target), runtime.currentUser(), true, runtime, runtime))
            {
                runtime.append(clearBrightRed);
                runtime.append("You must be invited first!\r");
                runtime.tell_user(runtime.currentUser());
                break;
            }

            player->followingUserAt6AA = static_cast<std::int16_t>(target);
            runtime.append(clearWhite);
            const auto *targetName = get_player_name(static_cast<int>(target), runtime);
            runtime.append("You are now following ");
            if (targetName)
            {
                runtime.append(targetName);
            }
            runtime.append("\r");
            runtime.tell_user(runtime.currentUser());

            runtime.append(clearWhite);
            const auto *actorName = get_player_name(runtime.currentUser(), runtime);
            if (actorName)
            {
                runtime.append(actorName);
            }
            runtime.append(" started to follow you.\r");
            runtime.prfPrompt(static_cast<int>(target));
            runtime.tell_user(static_cast<int>(target));
            runtime.clearGroupMessageState(runtime.currentUser());
            break;
        }
        case 2:
            runtime.append("Following a monster - Not implemented yet.\r");
            runtime.tell_user(runtime.currentUser());
            break;
        case 4:
        case 8:
        case 0x10:
            runtime.append(clearLine);
            runtime.append("Why would you want to follow that?\r");
            runtime.tell_user(runtime.currentUser());
            break;
        default:
            runtime.append(clearLine);
            runtime.append("You don't see that anywhere!\r");
            runtime.tell_user(runtime.currentUser());
            break;
        }
        return true;
    }

    // 004541fb. Numeric arguments select a one-byte chat channel. JOIN GANG uses
    // the invitation list; every other nonnumeric argument follows a target.
    bool cmd_join(PlayerRecord *player, MultipleOptions &options, GangCache &gangs, GangInvitationList &invitations,
                  GangMembershipRuntime &membership, GroupCommandRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        if (runtime.argumentCount() < 2)
        {
            runtime.append(clearBrightRedOnBlack);
            runtime.append("Syntax: JOIN {group number} or {user name} or GANG {gangname}\r");
            runtime.tell_user(runtime.currentUser());
            return true;
        }

        const auto *first = runtime.argument(1);
        const auto channel = std::atol(first);
        const bool validChannel = (channel >= 1 && channel <= 255) || (channel == 0 && runtime.sameas(first, "0") != 0);
        if (!validChannel)
        {
            if (runtime.argumentCount() < 3 || runtime.sameto(first, "gang") == 0)
            {
                return cmd_follow(player, options, runtime);
            }

            if (player->gangNameAt6C8[0] == '\0')
            {
                runtime.rstrin();
                join_gang(runtime.currentUser(), runtime.argument(2), runtime, gangs, invitations, runtime, membership);
                membership.savePlayer(runtime.currentUser());
            }
            else
            {
                runtime.append("You may not join another gang!  You are already a member of one.\r");
                runtime.tell_user(runtime.currentUser());
            }
            return true;
        }

        if (get_group_id(runtime.currentUser(), runtime) != 0)
        {
            appendChannelEvent(" just left your channel (", runtime);
            const auto excludedUser = runtime.currentUser();
            runtime.tellGroup(get_group_id(runtime.currentUser(), runtime), excludedUser);
        }
        set_group_id(runtime.currentUser(), static_cast<std::uint8_t>(channel), runtime);
        appendChannelEvent(" just joined your channel (", runtime);
        const auto excludedUser = runtime.currentUser();
        runtime.tellGroup(get_group_id(runtime.currentUser(), runtime), excludedUser);
        runtime.append(clearLine);
        const auto confirmationGroup = get_group_id(runtime.currentUser(), runtime);
        runtime.append("You just joined channel ");
        runtime.append(std::to_string(confirmationGroup));
        runtime.append(".\r");
        runtime.tell_user(runtime.currentUser());
        return true;
    }

    // 00453cba. With no GANG keyword LEAVE first stops following, otherwise it
    // exits the current chat channel. Only nonleaders may leave a persistent gang.
    bool cmd_leave(PlayerRecord *player, GangCache &gangs, GangInvitationList &invitations,
                   GroupCommandRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        if (runtime.argumentCount() >= 3)
        {
            return false;
        }
        if (runtime.argumentCount() == 2 && runtime.sameas(runtime.argument(1), "gang") != 0)
        {
            if (player->gangNameAt6C8[0] == '\0')
            {
                runtime.append(clearBlue);
                runtime.append("You are not currently in a gang.\r");
                runtime.tell_user(runtime.currentUser());
                return true;
            }
            auto *gang = gangs.get_gang_data(player->gangNameAt6C8);
            if (!gang || runtime.sameas(gang->leader, player->name) != 0)
            {
                runtime.append("You are the leader - you may not leave your gang. Use DISBAND GANG\r");
                runtime.tell_user(runtime.currentUser());
                return true;
            }

            runtime.append(clearBlue);
            runtime.append(player->name);
            runtime.append(" has left ");
            runtime.append(player->gangNameAt6C8);
            runtime.append(".\r");
            runtime.tellRoom(player->mapNumber, player->roomNumber, runtime.currentUser());
            runtime.append(clearBlue);
            runtime.append("You have left ");
            runtime.append(player->gangNameAt6C8);
            runtime.append(".\r");
            runtime.tell_user(runtime.currentUser());
            remove_from_gang(runtime.currentUser(), player->gangNameAt6C8, runtime, gangs, invitations, runtime,
                             runtime);
            runtime.savePlayer(runtime.currentUser());
            return true;
        }

        if (player->followingUserAt6AA != -1)
        {
            stop_following(player->followingUserAt6AA, runtime.currentUser(), runtime);
            return true;
        }
        if (get_group_id(runtime.currentUser(), runtime) == 0)
        {
            return false;
        }
        appendChannelEvent(" just left your group (", runtime);
        const auto excludedUser = runtime.currentUser();
        runtime.tellGroup(get_group_id(runtime.currentUser(), runtime), excludedUser);
        runtime.append(clearLine);
        const auto confirmationGroup = get_group_id(runtime.currentUser(), runtime);
        runtime.append("You just left group ");
        runtime.append(std::to_string(confirmationGroup));
        runtime.append(".\r");
        runtime.clearGroupMessageState(runtime.currentUser());
        runtime.tell_user(runtime.currentUser());
        set_group_id(runtime.currentUser(), 0, runtime);
        return true;
    }

    // 00456420. Invite a visible player into the travel-party graph, or route
    // INVITE MEMBER through the persistent gang invitation list.
    std::uint32_t cmd_invite(PlayerRecord *player, MultipleOptions &options, GangCache &gangs,
                             GangInvitationList &invitations, InviteCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        if (runtime.argumentCount() == 1)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: INVITE {user name}\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;

        GangRecord *gang = nullptr;
        const bool gangMode = runtime.argumentCount() >= 3 && player->gangNameAt6C8[0] != '\0' &&
                              (gang = gangs.get_gang_data(player->gangNameAt6C8)) != nullptr &&
                              runtime.sameto(runtime.argument(1), "member") != 0;

        if (gangMode && runtime.sameas(gang->leader, player->characterName.first) == 0 &&
            (player->flagsAt7D4 & 0x0100u) == 0)
        {
            runtime.append(clearBrightRedOnBlack);
            runtime.append("You must be the leader or a lieutenant of your gang to invite new members!\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        runtime.rstrin();
        const char *query = runtime.argument(gangMode ? 2 : 1);
        std::int32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        std::int32_t ordinal = 0;
        auto target = runtime.findActionTarget(player->roomNumber, player->mapNumber, query, targetType, auxiliary,
                                               ordinal, 0x82);
        if (gangMode && targetType == 0)
        {
            target =
                runtime.findAnyActionTarget(player->roomNumber, player->mapNumber, runtime.argument(2), targetType);
        }

        if ((targetType & 0x20) != 0)
        {
            terminate_multiple_matches(0, options, runtime);
            return 1;
        }
        terminate_multiple_matches(1, options, runtime);

        // The DLL uses argument one on these messages in both modes. For
        // INVITE MEMBER this consequently displays "member", not the name.
        if (targetType == 0)
        {
            runtime.append("You don't see ");
            runtime.append(runtime.argument(1));
            runtime.append(" here!\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }
        if (targetType != 1)
        {
            runtime.append(brightRed);
            runtime.append(gangMode ? "Syntax: INVITE MEMBER {user name}\r" : "Syntax: INVITE {user name}\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }
        if (target == static_cast<std::uint32_t>(runtime.currentUser()))
        {
            runtime.append(clearBrightRed);
            runtime.append("Why would you invite yourself?\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        const auto *targetPlayer = runtime.get_player(static_cast<int>(target));
        if (targetPlayer && targetPlayer->movementBlockAt5F6 != 0 && (player->flagsAt6F4 & 0x2000u) == 0)
        {
            runtime.append("You don't see ");
            runtime.append(runtime.argument(1));
            runtime.append(" here!\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }
        if (runtime.isUserForgotten(static_cast<int>(target), runtime.currentUser()))
        {
            runtime.append("You cannot invite ");
            runtime.append(runtime.argument(1));
            runtime.append(".\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        if (!gangMode)
        {
            player->groupRankAt6AC = 1;
            runtime.setPartyInviterName(static_cast<int>(target), get_player_name(runtime.currentUser(), runtime));
            if (add_to_group(runtime.currentUser(), static_cast<int>(target), false, runtime, runtime))
            {
                runtime.append(clearBoldBlue);
                const auto *pronoun = object_pronoun(runtime.currentUser(), runtime);
                const auto *actorName = get_player_name(runtime.currentUser(), runtime);
                if (actorName)
                {
                    runtime.append(actorName);
                }
                runtime.append(" has invited you to follow ");
                runtime.append(pronoun);
                runtime.append(".\r");
                runtime.prfPrompt(static_cast<int>(target));
                runtime.tell_user(static_cast<int>(target));
            }
            runtime.append(clearBoldBlue);
            const auto *targetName = get_player_name(static_cast<int>(target), runtime);
            runtime.append("You have invited ");
            if (targetName)
            {
                runtime.append(targetName);
            }
            runtime.append(" to follow you.\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        if (invite_to_gang(static_cast<int>(target), player->gangNameAt6C8, gangs, invitations, runtime))
        {
            runtime.append(clearBlue);
            runtime.append((player->flagsAt7D4 & 0x0100u) != 0 ? "Lieutenant " : "Gang leader ");
            runtime.append(player->characterName.first);
            runtime.append(" has invited you to join ");
            runtime.append(player->gangNameAt6C8);
            runtime.append(".\r");
            runtime.prfPrompt(static_cast<int>(target));
            runtime.tell_user(static_cast<int>(target));
        }
        runtime.append(clearBlue);
        const auto *targetName = get_player_name(static_cast<int>(target), runtime);
        runtime.append("You have invited ");
        if (targetName)
        {
            runtime.append(targetName);
        }
        runtime.append(" to join your gang.\r");
        runtime.tell_user(runtime.currentUser());
        return 1;
    }

    // 0045699f. Remove a party invitation/follower or exile an online or stored
    // player from the caller's gang, retaining the native authority hierarchy.
    std::uint32_t cmd_uninvite(PlayerRecord *player, MultipleOptions &options, GangCache &gangs,
                               GangInvitationList &invitations, UninviteCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const auto partySyntax = [&]
        {
            runtime.append(brightRed);
            runtime.append("Syntax: UNINVITE {user name}\r");
            runtime.tell_user(runtime.currentUser());
        };
        if (runtime.argumentCount() == 1)
        {
            partySyntax();
            return 1;
        }

        GangRecord *gang = nullptr;
        const bool gangMode = runtime.argumentCount() >= 3 && player->gangNameAt6C8[0] != '\0' &&
                              (gang = gangs.get_gang_data(player->gangNameAt6C8)) != nullptr &&
                              runtime.sameto(runtime.argument(1), "member") != 0;

        if (!gangMode)
        {
            runtime.rstrin();
            std::int32_t targetType = 0;
            std::uint32_t auxiliary = 0;
            std::int32_t ordinal = 0;
            auto target = runtime.findActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1),
                                                   targetType, auxiliary, ordinal, 0x82);
            if ((targetType & 0x20) != 0)
            {
                terminate_multiple_matches(0, options, runtime);
                return 1;
            }
            terminate_multiple_matches(1, options, runtime);
            if (targetType == 0)
            {
                target =
                    runtime.findAnyActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1), targetType);
            }
            if (targetType != 1)
            {
                partySyntax();
                return 1;
            }
            if (target == static_cast<std::uint32_t>(runtime.currentUser()))
            {
                runtime.append(clearBrightRed);
                runtime.append("Why would you uninvite yourself?\r");
                runtime.tell_user(runtime.currentUser());
                return 1;
            }

            stop_following(runtime.currentUser(), static_cast<int>(target), runtime);
            bool stillGrouped = false;
            for (auto &member : player->groupMembersAt6AE)
            {
                if (static_cast<std::int32_t>(member) == static_cast<std::int32_t>(target))
                {
                    member = -1;
                }
                if (member != -1)
                {
                    stillGrouped = true;
                }
            }
            if (!stillGrouped)
            {
                player->groupRankAt6AC = 0;
            }

            runtime.append(clearRed);
            if (const auto *name = get_player_name(static_cast<int>(target), runtime))
            {
                runtime.append(name);
            }
            runtime.append(" has been removed from your followers.\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        const bool actorIsLeader = runtime.sameas(gang->leader, player->characterName.first) != 0;
        const bool actorIsLieutenant = (player->flagsAt7D4 & 0x0100u) != 0;
        if (!actorIsLeader && !actorIsLieutenant)
        {
            runtime.append(clearBrightRedOnBlack);
            runtime.append("You must be the leader or lieutenant of your gang to uninvite members!\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }
        if (runtime.sameas(gang->leader, runtime.argument(2)) != 0)
        {
            runtime.append(normalWhiteOnBlack);
            runtime.append("You are not able to uninvite the gang leader.\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        runtime.rstrin();
        std::int32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        std::int32_t ordinal = 0;
        auto target = runtime.findActionTarget(player->roomNumber, player->mapNumber, runtime.argument(2), targetType,
                                               auxiliary, ordinal, 0x82);
        if ((targetType & 0x20) != 0)
        {
            terminate_multiple_matches(0, options, runtime);
            return 1;
        }
        terminate_multiple_matches(1, options, runtime);
        if (targetType == 0)
        {
            target =
                runtime.findAnyActionTarget(player->roomNumber, player->mapNumber, runtime.argument(2), targetType);
        }

        if (targetType == 0 || targetType == 2)
        {
            auto *mutableName = runtime.mutableArgument(2);
            if (!remove_offline_user_from_gang(mutableName, player->gangNameAt6C8, runtime, gangs, runtime))
            {
                runtime.append("You don't see ");
                runtime.append(mutableName);
                runtime.append(" here!\r");
            }
            else
            {
                runtime.append("You removed ");
                runtime.append(mutableName);
                runtime.append(" from your gang.\r");
            }
            runtime.tell_user(runtime.currentUser());
            return 1;
        }
        if (targetType != 1)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: UNINVITE MEMBER {user name}\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }
        if (target == static_cast<std::uint32_t>(runtime.currentUser()))
        {
            runtime.append(clearBrightRed);
            runtime.append("Why would you uninvite yourself?\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        const auto *targetPlayer = runtime.get_player(static_cast<int>(target));
        if (!targetPlayer)
        {
            return 1;
        }
        const bool targetIsLieutenant = (targetPlayer->flagsAt7D4 & 0x0100u) != 0;
        if (targetIsLieutenant && runtime.sameas(player->characterName.first, gang->leader) == 0)
        {
            runtime.append(normalWhiteOnBlack);
            runtime.append("You must be the gang leader to uninvite a lieutenant!\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }
        const bool targetIsLeader = runtime.sameas(targetPlayer->characterName.first, gang->leader) != 0;
        if (targetIsLeader && (player->flagsAt7D4 & 0x0100u) != 0)
        {
            runtime.append(normalWhiteOnBlack);
            runtime.append("Such insolence as this may not be tolerated if the gang leader were to be informed.\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        if (!remove_from_gang(static_cast<int>(target), player->gangNameAt6C8, runtime, gangs, invitations, runtime,
                              runtime))
        {
            runtime.append(clearBrightRed);
            const auto *targetName = get_player_name(static_cast<int>(target), runtime);
            if (targetName)
            {
                runtime.append(targetName);
            }
            runtime.append(" is not in your gang.\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        runtime.append(clearBlue);
        runtime.append((player->flagsAt7D4 & 0x0100u) != 0 ? "Lieutenant " : "Gang leader ");
        runtime.append(player->characterName.first);
        runtime.append(" has exiled you from ");
        runtime.append(player->gangNameAt6C8);
        runtime.append(".\r");
        runtime.prfPrompt(static_cast<int>(target));
        runtime.tell_user(static_cast<int>(target));
        runtime.append(clearBlue);
        const auto *targetName = get_player_name(static_cast<int>(target), runtime);
        runtime.append("You have removed ");
        if (targetName)
        {
            runtime.append(targetName);
        }
        runtime.append(" from your gang.\r");
        runtime.tell_user(runtime.currentUser());
        return 1;
    }

    // 004543f9. A bare BROADCAST lists the current channel. The apostrophe and
    // hyphen aliases carry their message in the command token itself.
    bool cmd_broadcast(PlayerRecord *player, GroupCommandRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        const auto firstGroup = get_group_id(runtime.currentUser(), runtime);
        if (firstGroup == 0 || runtime.argumentCount() < 2)
        {
            if (runtime.argumentCount() != 1 || get_group_id(runtime.currentUser(), runtime) == 0)
            {
                return false;
            }
            const auto *command = runtime.argument(0);
            if (std::strlen(command) < 2 || (command[0] != '\'' && command[0] != '-'))
            {
                runtime.append(clearLine);
                const auto headerGroup = get_group_id(runtime.currentUser(), runtime);
                runtime.append("The following users are on channel ");
                runtime.append(std::to_string(headerGroup));
                runtime.append(":\r");
                bool first = true;
                for (int candidate = 0; candidate < runtime.terminalCount(); ++candidate)
                {
                    if (!is_active_game_user(candidate, runtime))
                    {
                        continue;
                    }
                    const auto candidateGroup = get_group_id(candidate, runtime);
                    const auto currentGroup = get_group_id(runtime.currentUser(), runtime);
                    if (candidateGroup != currentGroup)
                    {
                        continue;
                    }
                    if (!first)
                    {
                        runtime.append(", ");
                    }
                    first = false;
                    if (const auto *name = get_player_name(candidate, runtime))
                    {
                        runtime.append(name);
                    }
                }
                runtime.append("\r");
                runtime.tell_user(runtime.currentUser());
                return true;
            }
        }

        runtime.rstrin();
        const auto messageGroup = get_group_id(runtime.currentUser(), runtime);
        if (messageGroup == 0 && runtime.profanityFilterEnabled() && runtime.containsProfanity(runtime.input()))
        {
            runtime.append(clearLine);
            runtime.append("You are using too much profanity - your message is not sent.\r");
            runtime.prfPrompt(runtime.currentUser());
            runtime.tell_user(runtime.currentUser());
            return false;
        }

        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                       "\x1b[[\x1b[1;33m| \b \b \b \b]");
        const auto *command = runtime.argument(0);
        const bool inlineMessage = command[0] == '\'' || command[0] == '-';
        const auto *message = inlineMessage ? command + 1 : runtime.argument(1);
        const auto *name = get_player_name(runtime.currentUser(), runtime);
        runtime.append("Broadcast from ");
        if (name)
        {
            runtime.append(name);
        }
        runtime.append(" \"");
        runtime.append(message);
        runtime.append("\"\r");
        runtime.tellGroup(get_group_id(runtime.currentUser(), runtime), -1);
        return true;
    }

} // namespace wccmmud
