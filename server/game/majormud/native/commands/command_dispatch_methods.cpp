#include "command_dispatch_methods.hpp"

#include "player_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto commandColour = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto warningColour = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto versionColour = "\x1b[[\x1b[0;37m| \b \b \b \b]";
        constexpr auto feedbackColour = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                        "\x1b[[\x1b[1;31m| \b \b \b \b]";

        bool allowedWhileMortallyWounded(std::int32_t command)
        {
            switch (command)
            {
            case 0x0c:
            case 0x0d:
            case 0x0e:
            case 0x0f:
            case 0x11:
            case 0x12:
            case 0x13:
            case 0x17:
            case 0x29:
            case 0x2b:
            case 0x2c:
            case 0x31:
            case 0x32:
            case 0x33:
            case 0x34:
            case 0x35:
            case 0x3a:
            case 0x47:
            case 0x4a:
            case 0x4b:
            case 0x57:
            case 0x6a:
            case 0x71:
            case 0x82:
                return true;
            default:
                return false;
            }
        }

        void tell(HandleCommandsRuntime &runtime, std::string_view text)
        {
            runtime.append(text);
            runtime.tell_user(runtime.currentUser());
        }

        void tellSyntax(HandleCommandsRuntime &runtime, std::string_view syntax)
        {
            runtime.append(warningColour);
            runtime.append(syntax);
            runtime.tell_user(runtime.currentUser());
        }

        void clearRestAndMeditation(PlayerRecord &player)
        {
            player.flagsAt6F4 &= 0xfbffu;
            player.flagsAt7C8 &= 0xfeffu;
        }

        std::uint32_t invoke(HandleCommandsRuntime &runtime, NativeCommandHandler handler, PlayerRecord &player,
                             std::int32_t first = 0, std::int32_t second = 0)
        {
            return runtime.invoke(handler, &player, first, second);
        }

        void handleTalkMode(HandleCommandsRuntime &runtime, PlayerRecord &player, std::uint32_t &result)
        {
            if (runtime.argumentCount() != 2)
            {
                tellSyntax(runtime, "Talk syntax is TALK {Fast/Slow}\r");
                return;
            }
            if (runtime.sameas(runtime.argument(1), "Fast") != 0)
            {
                set_talk_mode(runtime.currentUser(), 1, runtime);
            }
            else if (runtime.sameas(runtime.argument(1), "Slow") != 0)
            {
                set_talk_mode(runtime.currentUser(), 0, runtime);
            }
            else
            {
                result = 0;
            }
            (void)player;
        }

        void handleStatlineMode(HandleCommandsRuntime &runtime, std::uint32_t &result)
        {
            if (runtime.argumentCount() != 2)
            {
                tellSyntax(runtime, "Syntax: STATLINE {ON/OFF/FULL}\r");
                return;
            }
            if (runtime.sameas(runtime.argument(1), "on") != 0)
            {
                set_statline_mode(runtime.currentUser(), 1, runtime);
            }
            else if (runtime.sameas(runtime.argument(1), "off") != 0)
            {
                set_statline_mode(runtime.currentUser(), 0, runtime);
            }
            else if (runtime.sameas(runtime.argument(1), "full") != 0)
            {
                set_statline_mode(runtime.currentUser(), 2, runtime);
            }
            else
            {
                tellSyntax(runtime, "Syntax: STATLINE {ON/OFF/FULL}\r");
            }
            (void)result;
        }

        void handleUnequip(PlayerRecord &player, HandleCommandsRuntime &runtime)
        {
            clearRestAndMeditation(player);
            player.flagsAt6F4 &= 0xfffbu;
            player.movementBlockAt5F6 = 0;
            runtime.clearReadiedWeapon(runtime.currentUser());
        }

        void handleRemoveArmour(PlayerRecord &player, HandleCommandsRuntime &runtime)
        {
            if (runtime.argumentCount() == 1)
            {
                tellSyntax(runtime, "Syntax: REMOVE {item name}\r");
                return;
            }
            runtime.rstrin();
            player.flagsAt6F4 &= 0xfffbu;
            player.movementBlockAt5F6 = 0;
            clearRestAndMeditation(player);
            runtime.removeArmour(runtime.currentUser(), runtime.argument(1), false);
        }

        void handleStop(PlayerRecord &player, HandleCommandsRuntime &runtime)
        {
            clearRestAndMeditation(player);
            if (runtime.isInsideAutocombat(runtime.currentUser()))
            {
                runtime.displayAutocombatBroken(runtime.currentUser(), true);
            }
            runtime.killAutocombat(runtime.currentUser(), true);

            if ((player.flagsAt6F4 & 0x0002u) != 0)
            {
                runtime.append(clearLine);
                const auto *dragged = runtime.get_player(player.draggedUser);
                runtime.append("You are no longer dragging ");
                runtime.append(dragged ? dragged->name : "");
                runtime.append("\r");
                runtime.tell_user(runtime.currentUser());
                player.flagsAt6F4 &= 0xfffdu;
            }
            if ((player.flagsAt6F4 & 0x0004u) != 0)
            {
                runtime.append(clearLine);
                runtime.append("You are no longer sneaking.\r");
                runtime.tell_user(runtime.currentUser());
                player.flagsAt6F4 &= 0xfffbu;
            }
        }

        void handleRest(PlayerRecord &player, HandleCommandsRuntime &runtime)
        {
            if (runtime.isInsideAutocombat(runtime.currentUser()))
            {
                runtime.displayAutocombatBroken(runtime.currentUser(), false);
            }
            runtime.killAutocombat(runtime.currentUser(), true);

            if (player.spellStateAtBE >= 1)
            {
                tell(runtime, "You are too sick to rest!\r");
                return;
            }
            if ((player.flagsAt6F4 & 0x0400u) == 0)
            {
                runtime.append(clearLine);
                runtime.append(player.name);
                runtime.append(" stops to rest.\r");
                runtime.tellRoom(player.mapNumber, player.roomNumber, runtime.currentUser(), -1, 0, 1, 1, 0xff);
            }
            player.flagsAt6F4 |= 0x0400u;
            player.movementBlockAt5F6 = 0;
            player.flagsAt6F4 &= 0xfffbu;
            player.flagsAt7C8 &= 0xfeffu;
            player.restTickCounterAt7B2 = 0;
            tell(runtime, "You are now resting.\r");
        }

        void handleMeditate(PlayerRecord &player, HandleCommandsRuntime &runtime)
        {
            if (!runtime.userHasAbility(0xbbu, runtime.currentUser(), nullptr))
            {
                return;
            }

            if (runtime.isInsideAutocombat(runtime.currentUser()))
            {
                runtime.displayAutocombatBroken(runtime.currentUser(), false);
            }
            runtime.killAutocombat(runtime.currentUser(), true);
            if (player.spellStateAtBE >= 1)
            {
                tell(runtime, "You are too sick to meditate!\r");
                return;
            }
            if (static_cast<std::int32_t>(player.currentMana) >= static_cast<std::int32_t>(player.maximumMana))
            {
                player.currentMana = static_cast<std::int16_t>(player.maximumMana);
                tell(runtime, "Meditation will not help at this time.\r");
                return;
            }
            if ((player.flagsAt7C8 & 0x0100u) == 0)
            {
                runtime.append(clearLine);
                runtime.append(player.name);
                runtime.append(" kneels to meditate.\r");
                runtime.tellRoom(player.mapNumber, player.roomNumber, runtime.currentUser(), -1, 0, 1, 1, 0xff);
            }
            player.flagsAt7C8 |= 0x0100u;
            player.movementBlockAt5F6 = 0;
            player.flagsAt6F4 &= 0xfffbu;
            player.flagsAt6F4 &= 0xfbffu;
            player.meditationTickCounterAt7EB = 0;
            tell(runtime, "You are now meditating.\r");
        }

        void handleEquipSyntax(std::int32_t command, PlayerRecord &player, HandleCommandsRuntime &runtime,
                               std::uint32_t &result)
        {
            if (runtime.argumentCount() != 1)
            {
                result = invoke(runtime, NativeCommandHandler::equip, player, command);
                return;
            }
            switch (command)
            {
            case 0x2d:
                tellSyntax(runtime, "Syntax: READY {weapon name}\r");
                break;
            case 0x2e:
                tellSyntax(runtime, "Syntax: WEAR {item name}\r");
                break;
            case 0x62:
                tellSyntax(runtime, "Syntax: ARM {weapon name}\r");
                break;
            case 0x63:
                tellSyntax(runtime, "Syntax: WIELD {weapon name}\r");
                break;
            default:
                break;
            }
        }

        void handleActions(PlayerRecord &player, HandleCommandsRuntime &runtime, std::uint32_t &result)
        {
            if (runtime.argumentCount() == 1 || ljnsame(runtime.argument(1), "list", runtime) != 0)
            {
                runtime.displayListOfActions();
            }
            else if (ljnsame(runtime.argument(1), "on", runtime) != 0)
            {
                player.flagsAt700 &= 0xfdffu;
            }
            else if (ljnsame(runtime.argument(1), "off", runtime) != 0)
            {
                player.flagsAt700 |= 0x0200u;
            }
            else
            {
                result = 0;
            }
        }

    } // namespace

    // 00413655.
    std::uint32_t handle_commands(HandleCommandsRuntime &runtime)
    {
        if (runtime.argumentCount() == 0)
        {
            return 0;
        }

        runtime.useGameMessageBlock();
        std::int32_t command = 0;
        std::uint32_t result = runtime.parseCommand(command, runtime.argument(0));
        if (result == 0)
        {
            runtime.resetMessageBlock();
            return 0;
        }

        auto *player = runtime.get_player(runtime.currentUser());
        if (!player)
        {
            runtime.resetMessageBlock();
            return 0;
        }
        if (player->delay != 0)
        {
            runtime.resetMessageBlock();
            return 2;
        }

        if ((player->healthAtB0 < 1 || (player->flagsAt6F4 & 0x0800u) != 0) && !allowedWhileMortallyWounded(command))
        {
            runtime.append(warningColour);
            runtime.append("You may not do that while you are mortally wounded!\r");
            runtime.tell_user(runtime.currentUser());
            command = 10;
            runtime.resetMessageBlock();
            return result;
        }

        (void)runtime.appendWithResult(commandColour);

        if (command >= 0 && command <= 9)
        {
            clearRestAndMeditation(*player);
            result = invoke(runtime, NativeCommandHandler::move, *player, command);
            runtime.resetMessageBlock();
            return result;
        }

        switch (command)
        {
        case 0x0b:
            result = invoke(runtime, NativeCommandHandler::attack, *player, command);
            break;
        case 0x0c:
            if (runtime.argumentCount() == 1)
            {
                runtime.helpText(nullptr);
            }
            else
            {
                runtime.rstrin();
                runtime.helpText(runtime.argument(1));
            }
            break;
        case 0x0d:
            if (runtime.argumentCount() == 1)
            {
                runtime.append("You may not save your character.  You must exit normally so that \r");
                runtime.append("your character may be saved properly.  Note that the game will \r");
                runtime.append("automatically save your character on a routine basis while playing.\r");
                runtime.tell_user(runtime.currentUser());
            }
            else
            {
                result = 0;
            }
            break;
        case 0x0e:
            result = invoke(runtime, NativeCommandHandler::look, *player, command);
            break;
        case 0x0f:
            result = 0;
            break;
        case 0x10:
            result = invoke(runtime, NativeCommandHandler::map, *player, command);
            break;
        case 0x11:
            if (runtime.argumentCount() == 1)
            {
                runtime.showStatus(runtime.currentUser());
            }
            else
            {
                result = 0;
            }
            break;
        case 0x12:
            if (runtime.argumentCount() == 1)
            {
                runtime.showHealth(runtime.currentUser());
            }
            else
            {
                result = 0;
            }
            break;
        case 0x13:
            if (runtime.argumentCount() == 1)
            {
                runtime.displayInventoryItems(runtime.currentUser());
            }
            else
            {
                result = 0;
            }
            break;
        case 0x14:
        case 0x6b:
            if (runtime.argumentCount() == 1)
            {
                runtime.displayUsersSpells(runtime.currentUser(), command);
            }
            else
            {
                result = 0;
            }
            break;
        case 0x15:
            result = invoke(runtime, NativeCommandHandler::light, *player, command);
            break;
        case 0x16:
        case 0x6e:
            result = invoke(runtime, NativeCommandHandler::use, *player, command);
            break;
        case 0x17:
            if (runtime.argumentCount() == 1)
            {
                runtime.displayUsersKeys(runtime.currentUser());
            }
            else
            {
                result = 0;
            }
            break;
        case 0x18:
            result = invoke(runtime, NativeCommandHandler::eat, *player, command);
            break;
        case 0x19:
            result = invoke(runtime, NativeCommandHandler::drink, *player, command);
            break;
        case 0x1a:
            result = invoke(runtime, NativeCommandHandler::get, *player, command);
            break;
        case 0x1b:
            result = invoke(runtime, NativeCommandHandler::drop, *player, command);
            break;
        case 0x1c:
            result = invoke(runtime, NativeCommandHandler::track, *player, command);
            break;
        case 0x1d:
            result = invoke(runtime, NativeCommandHandler::tame, *player, command);
            break;
        case 0x1e:
            result = invoke(runtime, NativeCommandHandler::mesmerize, *player, command);
            break;
        case 0x1f:
        case 0x6c:
            result = invoke(runtime, NativeCommandHandler::cast, *player, command, 1);
            break;
        case 0x20:
            result = invoke(runtime, NativeCommandHandler::give, *player, command);
            break;
        case 0x21:
        case 0x22:
        case 0x27:
        case 0x28:
            result = 0;
            break;
        case 0x23:
            result = invoke(runtime, NativeCommandHandler::rob, *player, command);
            break;
        case 0x24:
            result = invoke(runtime, NativeCommandHandler::list, *player, command);
            break;
        case 0x25:
            result = invoke(runtime, NativeCommandHandler::buy, *player, command);
            break;
        case 0x26:
            result = invoke(runtime, NativeCommandHandler::sell, *player, command);
            break;
        case 0x29:
            result = invoke(runtime, NativeCommandHandler::whisper, *player, command);
            break;
        case 0x2a:
            result = invoke(runtime, NativeCommandHandler::join, *player, command);
            break;
        case 0x2b:
            result = invoke(runtime, NativeCommandHandler::broadcast, *player, command);
            break;
        case 0x2c:
        case 0x31:
            result = invoke(runtime, NativeCommandHandler::suicide, *player, command);
            break;
        case 0x2d:
        case 0x2e:
        case 0x62:
        case 0x63:
            handleEquipSyntax(command, *player, runtime, result);
            break;
        case 0x2f:
            handleUnequip(*player, runtime);
            break;
        case 0x30:
            result = invoke(runtime, NativeCommandHandler::follow, *player, command);
            break;
        case 0x32:
            result = invoke(runtime, NativeCommandHandler::identity, *player, command);
            break;
        case 0x33:
            result = invoke(runtime, NativeCommandHandler::topTen, *player, command);
            break;
        case 0x34:
        case 0x47:
            if (runtime.argumentCount() == 1)
            {
                set_room_description_mode(0, runtime.currentUser(), runtime);
                tell(runtime, "Quiet mode set\r");
            }
            else
            {
                result = 0;
            }
            break;
        case 0x35:
            if (runtime.argumentCount() == 1)
            {
                set_room_description_mode(1, runtime.currentUser(), runtime);
                tell(runtime, "Verbose mode set\r");
            }
            else
            {
                result = 0;
            }
            break;
        case 0x36:
        case 0x37:
        case 0x48:
            result = 0;
            break;
        case 0x38:
            result = invoke(runtime, NativeCommandHandler::leave, *player, command);
            break;
        case 0x39:
            handleTalkMode(runtime, *player, result);
            break;
        case 0x3a:
            if (runtime.argumentCount() == 1)
            {
                runtime.displayUserScan(0);
            }
            else
            {
                result = 0;
            }
            break;
        case 0x3b:
            result = invoke(runtime, NativeCommandHandler::stock, *player, command);
            break;
        case 0x3c:
            result = invoke(runtime, NativeCommandHandler::smash, *player, command);
            break;
        case 0x3d:
            result = invoke(runtime, NativeCommandHandler::killblow, *player, command);
            break;
        case 0x3e:
            result = invoke(runtime, NativeCommandHandler::backstab, *player, command);
            break;
        case 0x3f:
            result = invoke(runtime, NativeCommandHandler::guard, *player, command);
            break;
        case 0x40:
            result = invoke(runtime, NativeCommandHandler::sneak, *player, command);
            break;
        case 0x41:
            result = invoke(runtime, NativeCommandHandler::hide, *player, command);
            break;
        case 0x42:
            result = invoke(runtime, NativeCommandHandler::picklock, *player, command);
            break;
        case 0x43:
            result = invoke(runtime, NativeCommandHandler::search, *player, command);
            break;
        case 0x44:
            if (runtime.argumentCount() == 3 && runtime.sameas(runtime.argument(1), "trap") != 0)
            {
                result = invoke(runtime, NativeCommandHandler::disarm, *player);
            }
            else
            {
                handleUnequip(*player, runtime);
            }
            break;
        case 0x45:
            handleRemoveArmour(*player, runtime);
            break;
        case 0x46:
            handleRest(*player, runtime);
            break;
        case 0x49:
            if (runtime.argumentCount() == 1)
            {
                std::int32_t light = 0;
                std::string_view description;
                if (runtime.canSee(runtime.currentUser(), player, light, description))
                {
                    runtime.displayVisibleExits(runtime.currentUser(), 0, true);
                }
            }
            else
            {
                result = 0;
            }
            break;
        case 0x4a:
            handleStatlineMode(runtime, result);
            break;
        case 0x4b:
            if (runtime.argumentCount() == 1)
            {
                runtime.displayProfile(runtime.currentUser());
            }
            else
            {
                result = 0;
            }
            break;
        case 0x4c:
            result = invoke(runtime, NativeCommandHandler::deposit, *player, command);
            break;
        case 0x4d:
            result = invoke(runtime, NativeCommandHandler::withdraw, *player, command);
            break;
        case 0x4e:
            result = invoke(runtime, NativeCommandHandler::borrow, *player, command);
            break;
        case 0x4f:
            result = invoke(runtime, NativeCommandHandler::repay, *player, command);
            break;
        case 0x50:
            result = invoke(runtime, NativeCommandHandler::bankbook, *player, command);
            break;
        case 0x51:
            result = invoke(runtime, NativeCommandHandler::open, *player, command);
            break;
        case 0x52:
            result = invoke(runtime, NativeCommandHandler::close, *player, command);
            break;
        case 0x53:
            handleStop(*player, runtime);
            break;
        case 0x54:
            result = invoke(runtime, NativeCommandHandler::aid, *player, command);
            break;
        case 0x55:
            result = invoke(runtime, NativeCommandHandler::drag, *player, command);
            break;
        case 0x56:
        case 0x59:
            result = 0;
            break;
        case 0x57:
            result = invoke(runtime, NativeCommandHandler::sysop, *player, command);
            break;
        case 0x58:
            result = invoke(runtime, NativeCommandHandler::bash, *player, command);
            break;
        case 0x5a:
            result = invoke(runtime, NativeCommandHandler::kick, *player, command);
            break;
        case 0x5b:
            result = invoke(runtime, NativeCommandHandler::equip, *player, command);
            break;
        case 0x5c:
            result = invoke(runtime, NativeCommandHandler::invite, *player, command);
            break;
        case 0x5d:
            result = invoke(runtime, NativeCommandHandler::uninvite, *player, command);
            break;
        case 0x5e:
        case 0x5f:
        case 0x78:
            clearRestAndMeditation(*player);
            if (runtime.argumentCount() == 1)
            {
                runtime.changeUserRank(runtime.currentUser(), command == 0x5e ? 2 : command == 0x5f ? 1 : 0);
            }
            else
            {
                result = 0;
            }
            break;
        case 0x60:
            if (runtime.argumentCount() == 1)
            {
                tellSyntax(runtime, "Syntax: STASH {Item Name}\r");
            }
            else
            {
                result = invoke(runtime, NativeCommandHandler::hide, *player, command);
            }
            break;
        case 0x61:
            result = invoke(runtime, NativeCommandHandler::punch, *player, command);
            break;
        case 0x64:
            result = invoke(runtime, NativeCommandHandler::train, *player, command);
            break;
        case 0x65:
            if (runtime.argumentCount() == 1)
            {
                runtime.displayParty(runtime.currentUser());
            }
            else
            {
                result = 0;
            }
            break;
        case 0x66:
            if (runtime.argumentCount() == 1)
            {
                player->pagingEnabledAt6E1 = player->pagingEnabledAt6E1 == 0;
                runtime.append("Paging is now set to ");
                runtime.append(player->pagingEnabledAt6E1 == 0 ? "Off" : "Ok");
                runtime.append("\r");
                runtime.tell_user(runtime.currentUser());
                runtime.savePlayer(runtime.currentUser());
            }
            else
            {
                result = 0;
            }
            break;
        case 0x67:
            result = invoke(runtime, NativeCommandHandler::lock, *player, command);
            break;
        case 0x68:
            result = invoke(runtime, NativeCommandHandler::set, *player, command);
            break;
        case 0x69:
            result = invoke(runtime, NativeCommandHandler::jumpkick, *player, command);
            break;
        case 0x6a:
            result = invoke(runtime, NativeCommandHandler::experience, *player, command);
            break;
        case 0x6d:
        case 0x6f:
            result = 0;
            break;
        case 0x70:
            result = invoke(runtime, NativeCommandHandler::create, *player, command);
            break;
        case 0x71:
            if (runtime.argumentCount() == 1)
            {
                runtime.append(feedbackColour);
                runtime.append("Syntax: FEEDBACK {comments}\r");
                runtime.tell_user(runtime.currentUser());
            }
            else
            {
                runtime.rstrin();
                runtime.sendFeedbackMail(runtime.currentUser());
                runtime.append(clearLine);
                runtime.append("Thank you for your input... email sent.\r");
                runtime.tell_user(runtime.currentUser());
            }
            break;
        case 0x72:
            result = invoke(runtime, NativeCommandHandler::broadgang, *player, command);
            break;
        case 0x73:
            result = invoke(runtime, NativeCommandHandler::ask, *player, command);
            break;
        case 0x74:
            result = invoke(runtime, NativeCommandHandler::greet, *player, command);
            break;
        case 0x75:
            result = invoke(runtime, NativeCommandHandler::disband, *player, command);
            break;
        case 0x76:
            result = 0;
            break;
        case 0x77:
            result = invoke(runtime, NativeCommandHandler::forgive, *player, command);
            break;
        case 0x79:
            result = invoke(runtime, NativeCommandHandler::quit, *player);
            break;
        case 0x7a:
            result = invoke(runtime, NativeCommandHandler::share, *player, command);
            break;
        case 0x7b:
            result = invoke(runtime, NativeCommandHandler::displayCurrency, *player, runtime.currentUser());
            break;
        case 0x7c:
            handleActions(*player, runtime, result);
            break;
        case 0x7d:
            result = invoke(runtime, NativeCommandHandler::directMessage, *player, command);
            break;
        case 0x7e:
            result = invoke(runtime, NativeCommandHandler::gossip, *player, command);
            break;
        case 0x7f:
            result = invoke(runtime, NativeCommandHandler::appraise, *player, command);
            break;
        case 0x80:
            result = invoke(runtime, NativeCommandHandler::auction, *player, command);
            break;
        case 0x81:
            result = invoke(runtime, NativeCommandHandler::purge, *player, command);
            break;
        case 0x82:
            result = invoke(runtime, NativeCommandHandler::global, *player, command);
            break;
        case 0x83:
            result = invoke(runtime, NativeCommandHandler::forget, *player, runtime.currentUser());
            break;
        case 0x84:
            result = invoke(runtime, NativeCommandHandler::promote, *player, command);
            break;
        case 0x85:
            result = invoke(runtime, NativeCommandHandler::demote, *player, command);
            break;
        case 0x86:
            result = invoke(runtime, NativeCommandHandler::unstock, *player, command);
            break;
        case 0x87:
            result = invoke(runtime, NativeCommandHandler::markup, *player, command);
            break;
        case 0x88:
            handleMeditate(*player, runtime);
            break;
        case 0x89:
            if (runtime.argumentCount() == 1)
            {
                runtime.append(versionColour);
                runtime.append("MajorMUD v 1.11p-WG3NT (Dec 30 2005 14:20:26)\r");
                runtime.tell_user(runtime.currentUser());
            }
            else
            {
                result = 0;
            }
            break;
        default:
            result = 0;
            break;
        }

        runtime.resetMessageBlock();
        return result;
    }

} // namespace wccmmud
