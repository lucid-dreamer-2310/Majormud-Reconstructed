#include "chat_command_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto whisperGreen = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                      "\x1b[[\x1b[32m| \b \b \b]";
        constexpr auto directGreen = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                     "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr auto privateWhite = "\x1b[[\x1b[0;37m| \b \b \b \b]";
        constexpr auto profanityWarning = "You are using too much profanity - your message is not sent.\r";

        bool rejectProfanity(const char *message, bool repeatClear, ChatCommandRuntime &runtime)
        {
            if (!runtime.profanityFilterEnabled() || !runtime.containsProfanity(message))
            {
                return false;
            }
            if (repeatClear)
            {
                runtime.append(clearLine);
            }
            runtime.append(profanityWarning);
            runtime.prfPrompt(runtime.currentUser());
            runtime.tell_user(runtime.currentUser());
            return true;
        }

    } // namespace

    // 00469431.
    bool cmd_gossip(PlayerRecord &player, ChatCommandRuntime &runtime)
    {
        const int user = runtime.currentUser();
        if (runtime.argumentCount() == 1)
        {
            if ((player.flagsAt7D4 & 0x0002U) != 0)
            {
                player.flagsAt7D4 &= 0xfffdU;
                runtime.append("You will now receive gossip messages.\r");
            }
            else
            {
                player.flagsAt7D4 |= 0x0002U;
                runtime.append("You will no longer receive gossip messages.\r");
            }
            runtime.tell_user(user);
            return true;
        }
        if (runtime.gossipRestricted(user))
        {
            runtime.append("You may not use gossip - please contact your sysop.\r");
            runtime.tell_user(user);
            return true;
        }
        if ((player.flagsAt7D4 & 0x0002U) != 0)
        {
            runtime.append("You may not use gossip while your gossip is turned off.\r");
            runtime.append("Type 'gossip' to turn gossip on again.\r");
            runtime.tell_user(user);
            return true;
        }

        runtime.append(clearLine);
        runtime.rstrin();
        const auto *message = runtime.argument(1);
        if (rejectProfanity(message, true, runtime))
        {
            return false;
        }
        // Native prf boundaries: "%s gossips: " then "%s\r".
        runtime.append(std::string(player.name) + " gossips: ");
        tell_game(-1, 2, false, 0xff, runtime);
        runtime.append(std::string(message) + "\r");
        tell_game(-1, 2, true, 0x0e, runtime);
        return true;
    }

    // 004695bf.
    bool cmd_auction(PlayerRecord &player, ChatCommandRuntime &runtime)
    {
        const int user = runtime.currentUser();
        if (runtime.argumentCount() == 1)
        {
            if ((player.flagsAt7D4 & 0x0004U) != 0)
            {
                player.flagsAt7D4 &= 0xfffbU;
                runtime.append("You will now receive auction messages.\r");
            }
            else
            {
                player.flagsAt7D4 |= 0x0004U;
                runtime.append("You will no longer receive auction messages.\r");
            }
            runtime.tell_user(user);
            return true;
        }
        if (runtime.auctionRestricted(user))
        {
            runtime.append("You may not use auction - please contact your sysop.\r");
            runtime.tell_user(user);
            return true;
        }
        if ((player.flagsAt7D4 & 0x0004U) != 0)
        {
            runtime.append("You may not use auction while your auction is turned off.\r");
            runtime.append("Type 'auction' to turn auction on again.\r");
            runtime.tell_user(user);
            return true;
        }

        runtime.append(clearLine);
        runtime.rstrin();
        const auto *message = runtime.argument(1);
        if (rejectProfanity(message, false, runtime))
        {
            return false;
        }
        // Native prf boundaries: "%s auctions: " then "%s\r".
        runtime.append(std::string(player.name) + " auctions: ");
        tell_game(-1, 4, false, 0xff, runtime);
        runtime.append(std::string(message) + "\r");
        tell_game(-1, 4, true, 0x0e, runtime);
        return true;
    }

    namespace
    {
        void tellPrivateStatus(PrivateMessageRuntime &runtime, std::string_view text)
        {
            runtime.append(text);
            runtime.tell_user(runtime.currentUser());
        }
    } // namespace

    // 004571f2. The slash form stores the recipient in argv[0] and the message in
    // argv[1]; the word form uses argv[1] and argv[2]. A bare "/" is refused
    // before any lookup, so every get_user_number result keeps its own branch.
    bool cmd_whisper(PlayerRecord *player, PlayerRecords &players, PrivateMessageRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        const int sender = runtime.currentUser();
        if (runtime.argumentCount() == 1)
        {
            tellPrivateStatus(runtime, "You have to telepath something!\r");
            return true;
        }

        const auto *command = runtime.argument(0);
        if (command[0] == '/' && command[1] == '\0')
        {
            tellPrivateStatus(runtime, "You have to specify a person to telepath to.\r");
            return true;
        }
        const int recipient = command[0] == '/' ? runtime.getUserNumber(command + 1, false)
                                                : runtime.getUserNumber(runtime.argument(1), false);
        if (recipient == -2)
        {
            return true;
        }
        if ((player->flagsAt700 & 0x20) != 0)
        {
            tellPrivateStatus(runtime, "You may not telepath while you are blocking telepaths.\r");
            return true;
        }
        if (recipient < 0 || recipient >= runtime.terminalCount() || recipient == sender)
        {
            tellPrivateStatus(runtime,
                              recipient == sender ? "Why are you telepathing to yourself?\r" : "Cannot find user!\r");
            return true;
        }

        auto *target = players.get_player(recipient);
        if (!target || target->pageCountAt6FD > target->maximumPagesAt6FE || (target->flagsAt700 & 0x20) != 0 ||
            runtime.isUserForgotten(recipient, sender))
        {
            runtime.append(privateWhite);
            tellPrivateStatus(runtime, "--- Telepath Not Sent ---\r");
            return true;
        }

        ++target->pageCountAt6FD;
        runtime.rstrin();
        runtime.append(whisperGreen);
        const bool inlineForm = runtime.input()[0] == '/';
        if (!inlineForm && runtime.argumentCount() < 3)
        {
            tellPrivateStatus(runtime, "What do you really mean?\r");
            return true;
        }
        // One prf("%s telepaths: %s%s\r") and one prf("--- Telepath Sent to %s ---\r").
        std::string line(player->name);
        line += " telepaths: ";
        line += runtime.userColourPrefix(target->colourModeAt7D0);
        line += runtime.argument(inlineForm ? 1 : 2);
        line += '\r';
        runtime.append(line);
        runtime.prfPrompt(recipient);
        runtime.tell_user(recipient);

        runtime.append(privateWhite);
        runtime.append(std::string("--- Telepath Sent to ") + target->name + " ---\r");
        runtime.tell_user(sender);
        return true;
    }

    // 0045748d. Direct messages require the recipient to be in the same room and
    // visible to room speech; bystanders receive a third-person version.
    bool cmd_direct_message(PlayerRecord *player, PlayerRecords &players, PrivateMessageRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        const int sender = runtime.currentUser();
        if (runtime.argumentCount() == 1)
        {
            tellPrivateStatus(runtime, "You have to direct something!\r");
            return true;
        }

        // A bare ">" is refused before any lookup, so every get_user_number result keeps its own branch.
        const auto *command = runtime.argument(0);
        if (command[0] == '>' && command[1] == '\0')
        {
            tellPrivateStatus(runtime, "You have to specify a person to direct to.\r");
            return true;
        }
        const int recipient = command[0] == '>' ? runtime.getUserNumber(command + 1, false)
                                                : runtime.getUserNumber(runtime.argument(1), false);
        if (recipient == -2)
        {
            return true;
        }
        if (recipient < 0 || recipient >= runtime.terminalCount() || recipient == sender)
        {
            tellPrivateStatus(runtime, recipient == sender ? "Why are you directing messages to yourself?\r"
                                                           : "Cannot find user!\r");
            return true;
        }
        if ((player->flagsAt6F4 & 0x0100) != 0)
        {
            runtime.append(directGreen);
            tellPrivateStatus(runtime, "You may not direct any messages right now.\r");
            return true;
        }

        auto *target = players.get_player(recipient);
        if (!target || target->roomNumber != player->roomNumber || target->mapNumber != player->mapNumber ||
            target->movementBlockAt5F6 != 0)
        {
            runtime.append(privateWhite);
            tellPrivateStatus(runtime, "--- Message Not Sent ---\r");
            return true;
        }

        ++target->pageCountAt6FD;
        runtime.rstrin();
        runtime.append(directGreen);
        const bool inlineForm = runtime.input()[0] == '>';
        if (!inlineForm && runtime.argumentCount() < 3)
        {
            tellPrivateStatus(runtime, "What do you really mean?\r");
            return true;
        }
        const auto *message = runtime.argument(inlineForm ? 1 : 2);
        runtime.append(std::string(player->name) + " says (to you) \"" + message + "\"\r");
        runtime.prfPrompt(recipient);
        runtime.tell_user(recipient);

        runtime.append(directGreen);
        runtime.append(std::string(player->name) + " says (to " + target->name + ") \"" + message + "\"\r");
        runtime.tell_room(player->mapNumber, player->roomNumber, sender, recipient, 0, 1, 1, 0xff);
        runtime.append(privateWhite);
        runtime.append(std::string("--- Message Directed to ") + target->name + " ---\r");
        runtime.tell_user(sender);
        return true;
    }

} // namespace wccmmud
