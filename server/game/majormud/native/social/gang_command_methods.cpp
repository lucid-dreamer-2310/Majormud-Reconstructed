#include "gang_command_methods.hpp"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto clearGreen = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                    "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr auto yellow = "\x1b[[\x1b[0;33m| \b \b \b \b]";
        constexpr auto clearRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                  "\x1b[[\x1b[1;31m| \b \b \b \b]";
        // PROMOTE and DEMOTE prefix their syntax line with the plain bright-red sequence (004888d8).
        constexpr auto brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";

        // One native prf("<prefix>%s<suffix>", name).
        void appendNamed(GangCommandRuntime &runtime, std::string_view prefix, const char *name,
                         std::string_view suffix)
        {
            runtime.append(std::string(prefix) + std::string(name) + std::string(suffix));
        }

        bool loadOfflinePlayer(const char *suppliedName, PlayerRecord &player, RecordDatabase &database,
                               TextPrimitives &text)
        {
            std::string query = suppliedName ? suppliedName : "";
            database.dfaSetBlk(RecordTable::player);
            const auto keyBytes = query.size() + 1;
            bool found = database.dfaAcqLock(&player, sizeof player, query.c_str(), keyBytes, 1, 5, 0);
            if (!found)
            {
                if (!query.empty())
                {
                    query[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(query[0])));
                }
                found = database.dfaAcqLock(&player, sizeof player, query.c_str(), query.size() + 1, 1, 9, 0);
                if (!found || text.sameas(player.name, query.c_str()) == 0)
                {
                    found = database.dfaAcqLock(&player, sizeof player, query.c_str(), query.size() + 1, 1, 0x0b, 0);
                    if (!found || text.sameas(player.name, query.c_str()) == 0)
                    {
                        found = false;
                    }
                }
            }
            database.dfaRstBlk();
            return found;
        }

        void saveOfflineRankChange(PlayerRecord &player, bool promotion, RecordDatabase &database)
        {
            database.dfaSetBlk(RecordTable::player);
            if (database.dfaQuery(&player, 30, 0, 0x37))
            {
                const auto position = database.dfaAbs();
                database.dfaGetAbsLock(nullptr, position, 0, 0);
                if (!database.dfaUpdateDup(&player, sizeof player))
                {
                    database.internal_error(promotion ? "Failed (offgang) save player for promotion flag"
                                                      : "Failed (offgang) save player for demotion flag",
                                            -1);
                }
            }
            else if (!database.dfaInsertDup(&player, sizeof player))
            {
                database.internal_error(promotion ? "Duplicate user (offgang) during promotion flag?"
                                                  : "Duplicate user (offgang) during demotion flag?",
                                        -1);
            }
            database.dfaRstBlk();
        }
    } // namespace

    // 00457d4a. CREATE GANG and CREATE GUILD are aliases. CREATE ROOM performs a
    // series of reads in the DLL even though every ROOM branch emits the same
    // lease hint. Preserve their order and the native no-mutation behavior.
    std::uint32_t cmd_create(PlayerRecord *player, GangCache &gangs, RecordDatabase &database,
                             CreateCommandRuntime &runtime)
    {
        if (!player || runtime.argumentCount() < 3)
        {
            return 0;
        }
        // The DLL reloads these imported globals after host callbacks.
        if (runtime.sameas(runtime.argument(1), "gang") == 0 && runtime.sameas(runtime.argument(1), "guild") == 0)
        {
            if (runtime.sameas(runtime.argument(1), "room") != 0)
            {
                const auto leaseHint = [&]() -> std::uint32_t
                {
                    runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
                    runtime.append("If you are a gang leader you may lease a Gang House.\r");
                    runtime.tell_user(runtime.currentUser());
                    return 1;
                };
                std::int32_t direction = 0;
                if (runtime.parseCommand(direction, runtime.argument(2)) == 0 || direction >= 10)
                {
                    return leaseHint();
                }

                auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
                if (!room || (room->flagsAt564 & 4u) == 0)
                {
                    return leaseHint();
                }
                // In the 00457ffb branch, +0x444 is compared with the player's base,
                // which holds the BBS account name, not character name at +0x1e.
                if (runtime.sameas(reinterpret_cast<const char *>(room->unknown444), player->bbsName) == 0)
                {
                    return leaseHint();
                }
                if (room->exitRooms[direction] == 0)
                {
                    return leaseHint();
                }
                return leaseHint();
            }
            return 1;
        }

        if (player->experienceBillions == 0 && player->experienceRemainder < 100000)
        {
            runtime.append("You are not experienced enough to start your own gang!\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }
        if (player->gangNameAt6C8[0] != '\0')
        {
            runtime.append("You are already in one gang.  You cannot create another one.\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        runtime.rstrin();
        const auto length = std::strlen(runtime.argument(2));
        if (length >= sizeof(GangRecord::keyName))
        {
            runtime.append("The name you have chosen is too LONG: ");
            runtime.append(runtime.argument(2));
            runtime.append("\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }
        if (runtime.sameas(runtime.argument(2), "None") != 0)
        {
            runtime.append("You may not use 'None' as a gang name.\r");
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        char uppercase[20]{};
        std::strcpy(uppercase, runtime.argument(2));
        for (std::size_t index = 0; index < sizeof uppercase && uppercase[index]; ++index)
        {
            const auto value = static_cast<unsigned char>(std::toupper(static_cast<unsigned char>(uppercase[index])));
            uppercase[index] = static_cast<char>(value);
            if (value < 0x20 || value > 0x7e)
            {
                runtime.append("You have specified an invalid character in your gang name.\r");
                runtime.tell_user(runtime.currentUser());
                return 1;
            }
        }

        if (const auto *existing = gangs.get_gang_data(uppercase))
        {
            runtime.append("The name you have chosen is already being used!\r");
            if ((existing->flagsAt50 & 1u) == 0)
            {
                runtime.append(existing->leader);
                runtime.append(" is the leader of ");
                runtime.append(existing->displayName);
                runtime.append(".\r");
            }
            runtime.tell_user(runtime.currentUser());
            return 1;
        }

        GangRecord gang{};
        std::snprintf(gang.keyName, sizeof gang.keyName, "%s", uppercase);
        std::snprintf(gang.displayName, sizeof gang.displayName, "%s", runtime.argument(2));
        std::snprintf(gang.leader, sizeof gang.leader, "%s", player->name);
        gang.experience = 0;
        gang.dateCreated = runtime.today();
        gang.unknown1 = 0;
        gang.members = 1;
        gang.flagsAt50 = 0;

        database.dfaSetBlk(RecordTable::gang);
        const bool inserted = database.dfaInsertDup(&gang, sizeof gang);
        if (inserted)
        {
            std::snprintf(player->gangNameAt6C8, sizeof player->gangNameAt6C8, "%s", runtime.argument(2));
            runtime.append("Gang created.\r");
        }
        else
        {
            runtime.append("Gang already exists?  Not created.\r");
        }
        database.dfaRstBlk();
        runtime.tell_user(runtime.currentUser());
        return 1;
    }

    // 004585cc.
    std::uint32_t cmd_broadgang(PlayerRecord *player, GangCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        if (runtime.argumentCount() > 1 && player->gangNameAt6C8[0] != '\0')
        {
            runtime.rstrin();
            runtime.append(clearGreen);
            const char *message;
            if (runtime.argument(0)[0] == '\'' || runtime.argument(0)[0] == '-')
            {
                message = runtime.argument(0) + 1;
            }
            else
            {
                message = runtime.argument(1);
            }
            runtime.formatGangPath(runtime.playerNameForUser(runtime.currentUser()), message);
            runtime.tellGang(player->gangNameAt6C8);
            return 1;
        }
        if (runtime.argumentCount() == 1 && player->gangNameAt6C8[0] != '\0')
        {
            const bool onlineOnly = (player->flagsAt7D4 & 0x0008U) != 0;
            const int viewingUser = runtime.currentUser();
            runtime.displayGangMembers(player->gangNameAt6C8, viewingUser, onlineOnly);
            return 2;
        }
        runtime.append(clearLine);
        runtime.append("You are not in a gang at the present!\r");
        runtime.tell_user(runtime.currentUser());
        return 1;
    }

    // 00458725.
    std::uint32_t cmd_disband(PlayerRecord *player, GangCache &gangs, TextPrimitives &text, GangCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        if (runtime.argumentCount() == 2)
        {
            if (text.sameas(runtime.argument(1), "gang") != 0)
            {
                if (player->gangNameAt6C8[0] == '\0')
                {
                    runtime.append("You are not in a gang!\r");
                    runtime.tell_user(runtime.currentUser());
                    return 1;
                }
                auto *gang = gangs.get_gang_data(player->gangNameAt6C8);
                if (!gang)
                {
                    runtime.internalError("cant find gang", runtime.currentUser());
                    std::memset(player->gangNameAt6C8, 0, sizeof player->gangNameAt6C8);
                    return 1;
                }
                if (text.sameas(player->name, gang->leader) != 0)
                {
                    runtime.append("Are you sure you want to disband ");
                    runtime.append(gang->displayName);
                    runtime.append("? ");
                    runtime.tell_user(runtime.currentUser());
                    runtime.setCurrentHostSubstate(0x88);
                    return 2;
                }
                runtime.append("You are not the leader of the gang; "
                               "You may not disband it!\r");
                runtime.tell_user(runtime.currentUser());
                return 1;
            }
            if (text.sameas(runtime.argument(1), "party") != 0)
            {
                runtime.stopFollowing(runtime.currentUser(), -1);
                return 1;
            }
        }
        runtime.append(clearRed);
        runtime.append("Syntax: DISBAND {Party/Gang}\r");
        runtime.tell_user(runtime.currentUser());
        return 1;
    }

    // 0045adb4. Live lieutenants use bit 0x0100. Offline promotion uses bit
    // 0x0200 as a deferred-login notification instead of changing that live bit.
    std::uint32_t cmd_promote(PlayerRecord *player, GangCache &gangs, RecordDatabase &database, TextPrimitives &text,
                              GangRankRuntime &runtime)
    {
        return cmd_promote(
            player, [&](const char *name) { return gangs.get_gang_data(name); }, database, text, runtime);
    }

    std::uint32_t cmd_promote(PlayerRecord *player, const std::function<GangRecord *(const char *)> &lookup,
                              RecordDatabase &database, TextPrimitives &text, GangRankRuntime &runtime)
    {
        runtime.beginPromoteLog();
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        if (runtime.argumentCount() == 1)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: PROMOTE {user name}\r");
            runtime.tell_user(user);
            runtime.endPromoteLog();
            return 1;
        }
        if (runtime.argumentCount() != 2 || player->gangNameAt6C8[0] == '\0')
        {
            runtime.endPromoteLog();
            return 1;
        }

        auto *gang = lookup(player->gangNameAt6C8);
        if (!gang || text.sameas(gang->leader, player->name) == 0)
        {
            runtime.endPromoteLog();
            return 1;
        }

        std::uint8_t targetType = 0;
        const auto target =
            runtime.findAnyActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1), targetType);
        if (target == static_cast<std::uint32_t>(user))
        {
            // The PROMOTE command really emits this DEMOTE wording.
            runtime.append("You may not demote yourself to lieutenant. "
                           "Your gang needs a leader!\r");
            runtime.tell_user(user);
            return 1;
        }

        if (target != 0)
        {
            auto *member = runtime.get_player(static_cast<int>(target));
            if (!member)
            {
                runtime.rstrin();
                runtime.endPromoteLog();
                return 1;
            }
            if (text.sameas(member->gangNameAt6C8, player->gangNameAt6C8) == 0)
            {
                runtime.append("You may not promote somebody who is not in your gang!.\r");
                runtime.tell_user(user);
                return 1;
            }
            if (text.sameas(member->name, gang->leader) != 0)
            {
                runtime.append("You may not promote your gang leader!\r");
                runtime.tell_user(user);
                return 1;
            }
            member->flagsAt7D4 |= 0x0100U;
            runtime.append("Your gang leader has promoted you to the rank of lieutenant.\r");
            runtime.tell_user(static_cast<int>(target));
            appendNamed(runtime, "Gang member ", member->name, " has been notified of their promotion.\r");
            runtime.tell_user(user);
            runtime.rstrin();
            runtime.endPromoteLog();
            return 1;
        }

        PlayerRecord member{};
        if (!loadOfflinePlayer(runtime.argument(1), member, database, text))
        {
            runtime.append(brightRed);
            runtime.append("Syntax: PROMOTE {user name}\r");
            return 1; // Native path leaves the buffered syntax text unsent.
        }
        if (text.sameas(member.gangNameAt6C8, player->gangNameAt6C8) == 0)
        {
            appendNamed(runtime, "Perhaps you should invite ", member.name, " into your gang first.\r");
            runtime.tell_user(user);
            return 1;
        }
        if ((member.flagsAt7D4 & 0x0100U) != 0)
        {
            appendNamed(runtime, "Gang member ", member.name, " is already a lieutenant in your gang.\r");
            runtime.tell_user(user);
            return 1;
        }
        member.flagsAt7D4 |= 0x0200U;
        saveOfflineRankChange(member, true, database);
        appendNamed(runtime, "Gang member ", member.name,
                    " will be notified of their promotion next time they log on.\r");
        runtime.tell_user(user);
        return 1;
    }

    // 0045b193. Offline demotion always reaches the 0x0400 notification update:
    // the DLL constructs a zero-or-one Boolean, then tests bit 0x100 of it.
    std::uint32_t cmd_demote(PlayerRecord *player, GangCache &gangs, RecordDatabase &database, TextPrimitives &text,
                             GangRankRuntime &runtime)
    {
        return cmd_demote(
            player, [&](const char *name) { return gangs.get_gang_data(name); }, database, text, runtime);
    }

    std::uint32_t cmd_demote(PlayerRecord *player, const std::function<GangRecord *(const char *)> &lookup,
                             RecordDatabase &database, TextPrimitives &text, GangRankRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        if (runtime.argumentCount() == 1)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: DEMOTE {user name}\r");
            runtime.tell_user(user);
            return 1;
        }
        if (runtime.argumentCount() != 2 || player->gangNameAt6C8[0] == '\0')
        {
            return 1;
        }

        auto *gang = lookup(player->gangNameAt6C8);
        if (!gang || text.sameas(gang->leader, player->name) == 0)
        {
            return 1;
        }

        std::uint8_t targetType = 0;
        const auto target =
            runtime.findAnyActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1), targetType);
        if (target == static_cast<std::uint32_t>(user))
        {
            runtime.append("You wish to demote yourself from leader of your gang?\r");
            runtime.tell_user(user);
            return 1;
        }

        if (target != 0)
        {
            auto *member = runtime.get_player(static_cast<int>(target));
            if (!member)
            {
                runtime.rstrin();
                return 1;
            }
            if (text.sameas(member->gangNameAt6C8, player->gangNameAt6C8) == 0)
            {
                runtime.append("You may not demote someone who is not in your gang!\r");
                runtime.tell_user(user);
                return 1;
            }
            member->flagsAt7D4 &= 0xfeffU;
            runtime.append("Your gang leader has demoted you.\r");
            runtime.tell_user(static_cast<int>(target));
            appendNamed(runtime, "Gang member ", member->name, " has been notified of their demotion.\r");
            runtime.tell_user(user);
            runtime.rstrin();
            return 1;
        }

        PlayerRecord member{};
        if (!loadOfflinePlayer(runtime.argument(1), member, database, text))
        {
            runtime.append(brightRed);
            runtime.append("Syntax: DEMOTE {user name}\r");
            return 1;
        }
        if (text.sameas(member.gangNameAt6C8, player->gangNameAt6C8) == 0)
        {
            runtime.append("You may not demote somebody who is not in your gang.\r");
            runtime.tell_user(user);
            return 1;
        }
        member.flagsAt7D4 |= 0x0400U;
        saveOfflineRankChange(member, false, database);
        appendNamed(runtime, "Gang member ", member.name,
                    " will be notified of their demotion next time they log on.\r");
        runtime.tell_user(user);
        return 1;
    }

} // namespace wccmmud
