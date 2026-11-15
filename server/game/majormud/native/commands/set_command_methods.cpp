#include "set_command_methods.hpp"

#include <algorithm>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearLineWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                        "\x1b[[\x1b[1;37m| \b \b \b \b]";
        constexpr auto validSetOptions = "Valid SET options: SUICIDE, MAXPAGES, MAXAUCTION, MAXGOSSIP, "
                                         "FOLLOW, INTERRUPT, RECEIVE, WARNING, TELEPATH, ENTRANCES, TALK, "
                                         "PALETTE, PAGE, KEEP\r";

        bool matches(SetCommandRuntime &runtime, const char *supplied, const char *expected)
        {
            return runtime.sameto(supplied, expected) != 0;
        }

        void tell(SetCommandRuntime &runtime, std::string_view text)
        {
            runtime.append(text);
            runtime.tell_user(runtime.currentUser());
        }

        void tellToggle(SetCommandRuntime &runtime, PlayerRecord &player, std::uint16_t &flags, std::uint16_t mask,
                        std::string_view clearText, std::string_view setText)
        {
            if ((flags & mask) == 0)
            {
                flags = static_cast<std::uint16_t>(flags | mask);
                tell(runtime, setText);
            }
            else
            {
                flags = static_cast<std::uint16_t>(flags & ~mask);
                tell(runtime, clearText);
            }
            (void)player;
        }

        void toggleKeep(PlayerRecord &player, SetCommandRuntime &runtime, const SetCommandSettings &settings)
        {
            if ((player.flagsAt700 & 0x0400u) == 0)
            {
                player.flagsAt700 |= 0x0400u;
                runtime.append("If you die/reroll you will keep some of your experience.\r");
                if (!settings.keepExperienceEnabled)
                {
                    runtime.append("(Currently disabled on this system)\r");
                }
            }
            else
            {
                player.flagsAt700 &= 0xfbffu;
                runtime.append("If you die/reroll you will start with 0 experience.\r");
            }
            runtime.tell_user(runtime.currentUser());
        }

        void setKeep(PlayerRecord &player, const char *value, SetCommandRuntime &runtime,
                     const SetCommandSettings &settings)
        {
            if (matches(runtime, value, "off"))
            {
                player.flagsAt700 &= 0xfbffu;
                tell(runtime, "If you die/reroll you will start with 0 experience.\r");
                return;
            }
            if (matches(runtime, value, "on"))
            {
                player.flagsAt700 |= 0x0400u;
                runtime.append("If you die/reroll you will keep some of your experience.\r");
                if (!settings.keepExperienceEnabled)
                {
                    runtime.append("(Currently disabled on this system)\r");
                }
                runtime.tell_user(runtime.currentUser());
                return;
            }
            tell(runtime, "Valid KEEP options: ON, OFF\r");
        }

        void setLimit(std::uint8_t &destination, const char *source, std::string_view label, SetCommandRuntime &runtime)
        {
            auto value = runtime.atol(source);
            if (value > 0xff)
            {
                value = 0xff;
            }
            // TODO: fix (native behavior): negative values are not clamped and wrap
            // through the low byte (for example, -1 becomes 255).
            destination = static_cast<std::uint8_t>(value);
            // One native prf: "<label>%d\r".
            runtime.append(std::string(label) + std::to_string(static_cast<unsigned>(destination)) + "\r");
            runtime.tell_user(runtime.currentUser());
        }

        void setGender(PlayerRecord &player, const char *value, GenericRecordStore &permanentStore,
                       const CurrencyNames &currencyNames, SetCommandRuntime &runtime,
                       const SetCommandSettings &settings)
        {
            (void)permanentStore;
            if (settings.genderChangeGoldCost < 0)
            {
                tell(runtime, "You may not do that here!\r");
                return;
            }

            Currency payment{};
            payment.gold = static_cast<std::uint32_t>(settings.genderChangeGoldCost);
            const int user = runtime.currentUser();
            if (!check_currency(user, payment, runtime, settings.currencyRates))
            {
                tell(runtime, "You cannot afford to do that!\r");
                return;
            }

            char sex = 0;
            std::string_view freeMessage;
            std::string_view paidMessage;
            if (matches(runtime, value, "male"))
            {
                sex = 'M';
                freeMessage = "You are now male!\r";
                paidMessage = " and you are now male!\r";
            }
            else if (matches(runtime, value, "female"))
            {
                sex = 'F';
                freeMessage = "You are now female!\r";
                paidMessage = " and you are now female!\r";
            }
            else
            {
                tell(runtime, "Valid gender options: MALE, FEMALE\r");
                return;
            }

            player.sex = static_cast<std::uint8_t>(sex);
            runtime.append(clearLineWhite);
            if (settings.genderChangeGoldCost < 1)
            {
                runtime.append(freeMessage);
            }
            else
            {
                runtime.append("You hand over");
                (void)deduct_currency(user, payment, true, runtime, runtime, currencyNames, settings.currencyRates);
                runtime.append(paidMessage);
            }
            runtime.tell_user(user);
        }

        void toggleMessages(PlayerRecord &player, SetCommandRuntime &runtime)
        {
            if (player.visibilityLevelAt722 == 0)
            {
                player.visibilityLevelAt722 = 20;
                tell(runtime, "Only important messages will be displayed now.\r");
            }
            else if (player.visibilityLevelAt722 == 10)
            {
                player.visibilityLevelAt722 = 0;
                tell(runtime, "All messages will now be displayed.\r");
            }
            else
            {
                player.visibilityLevelAt722 = 10;
                tell(runtime, "Only some messages will be displayed now.\r");
            }
        }

        void setMessages(PlayerRecord &player, const char *value, SetCommandRuntime &runtime)
        {
            if (matches(runtime, value, "High"))
            {
                player.visibilityLevelAt722 = 0;
                tell(runtime, "All messages will now be displayed.\r");
            }
            else if (matches(runtime, value, "Medium"))
            {
                player.visibilityLevelAt722 = 10;
                tell(runtime, "Only some messages will be displayed now.\r");
            }
            else if (matches(runtime, value, "Low"))
            {
                player.visibilityLevelAt722 = 20;
                tell(runtime, "Only important messages will be displayed now.\r");
            }
            else
            {
                tell(runtime, "Valid messaging options: High, Medium, Low\r");
            }
        }

        bool handleToggle(PlayerRecord &player, const char *option, SetCommandRuntime &runtime,
                          const SetCommandSettings &settings, std::uint32_t &result)
        {
            const int user = runtime.currentUser();
            if (matches(runtime, option, "suicide"))
            {
                if (player.suicidePasswordAt6E4[0] != '\0')
                {
                    runtime.append("Enter the current password:");
                    runtime.configureSecureInput('*', 8);
                    runtime.setUserSubstate(user, 0x84);
                }
                else
                {
                    runtime.setUserSubstate(user, 0x85);
                    runtime.configureSecureInput('*', 8);
                    runtime.append("\rEnter New Password:");
                }
                runtime.tell_user(user);
                result = 2;
                return true;
            }
            if (matches(runtime, option, "keep"))
            {
                toggleKeep(player, runtime, settings);
                return true;
            }
            if (matches(runtime, option, "style"))
            {
                tellToggle(runtime, player, player.flagsAt700, 0x0800u,
                           "You will now receive fantasy style messages.\r",
                           "You will now receive technical style messages.\r");
                return true;
            }
            if (matches(runtime, option, "gossip"))
            {
                tellToggle(runtime, player, player.flagsAt7D4, 0x0002u, "You will now receive gossip messages.\r",
                           "You will no longer receive gossip messages.\r");
                return true;
            }
            if (matches(runtime, option, "auction"))
            {
                tellToggle(runtime, player, player.flagsAt7D4, 0x0004u, "You will now receive auction messages.\r",
                           "You will no longer receive auction messages.\r");
                return true;
            }
            if (matches(runtime, option, "speech") || matches(runtime, option, "talk"))
            {
                if (player.talkModeAt5F4 == 0)
                {
                    player.talkModeAt5F4 = 1;
                    tell(runtime, "Talking mode is fast now.\r");
                }
                else
                {
                    player.talkModeAt5F4 = 0;
                    tell(runtime, "Talking mode is slow now.\r");
                }
                return true;
            }
            if (matches(runtime, option, "responses"))
            {
                tellToggle(runtime, player, player.flagsAt700, 0x0100u, "Responses to talking will be verbose now.\r",
                           "Responses to talking will be brief now.\r");
                return true;
            }
            if (matches(runtime, option, "interrupt"))
            {
                tellToggle(runtime, player, player.flagsAt700, 0x0002u,
                           "PVP Combat will be displayed as normal messages.\r",
                           "PVP Combat will now interrupt your typing and output.\r");
                return true;
            }
            if (matches(runtime, option, "warning"))
            {
                tellToggle(runtime, player, player.flagsAt700, 0x0010u,
                           "You will no longer be stopped from performing evil actions.\r",
                           "You will now be warned and stopped from doing most evil actions.\r");
                return true;
            }
            if (matches(runtime, option, "telepath"))
            {
                tellToggle(runtime, player, player.flagsAt700, 0x0020u, "Telepaths will no longer be blocked.\r",
                           "Future telepaths will be blocked.\r");
                return true;
            }
            if (matches(runtime, option, "entrances"))
            {
                tellToggle(runtime, player, player.flagsAt7D4, 0x0001u,
                           "You will now see game broadcasts such as user entrances and exits.\r",
                           "You will no longer see game broadcasts such as user entrances and exits.\r");
                return true;
            }
            if (matches(runtime, option, "follow"))
            {
                tellToggle(runtime, player, player.flagsAt700, 0x0001u,
                           "You will see your normal room descriptions when following.\r",
                           "You will only see the fact that you have moved when following.\r");
                return true;
            }
            if (matches(runtime, option, "receive"))
            {
                tellToggle(runtime, player, player.flagsAt700, 0x0008u,
                           "You will now accept items/currency from other players.\r",
                           "You will refuse any gifts from other players.\r");
                return true;
            }
            if (matches(runtime, option, "page"))
            {
                if (player.pagingEnabledAt6E1 == 0)
                {
                    player.pagingEnabledAt6E1 = 1;
                    tell(runtime, "Paging is now set to Ok.\r");
                }
                else
                {
                    player.pagingEnabledAt6E1 = 0;
                    tell(runtime, "Paging is now set to Off.\r");
                }
                return true;
            }
            if (matches(runtime, option, "gang"))
            {
                tellToggle(runtime, player, player.flagsAt7D4, 0x0008u, "You will now see all gang members.\r",
                           "You will now only see online gang members.\r");
                return true;
            }
            if (matches(runtime, option, "maxpages"))
            {
                tell(runtime, "Please specify the maximum number of pages: SET MAXPAGES <n>\r");
                return true;
            }
            if (matches(runtime, option, "messages"))
            {
                toggleMessages(player, runtime);
                return true;
            }
            return false;
        }

        void setStyle(PlayerRecord &player, const char *value, SetCommandRuntime &runtime)
        {
            if (matches(runtime, value, "technical"))
            {
                player.flagsAt700 |= 0x0800u;
                // Native spelling retained.
                tell(runtime, "You will now receive techincal style messages.\r");
            }
            else if (matches(runtime, value, "fantasy"))
            {
                player.flagsAt700 &= 0xf7ffu;
                tell(runtime, "You will now receive fantasy style messages.\r");
            }
            else
            {
                tell(runtime, "Valid style options: TECHNICAL, FANTASY\r");
            }
        }

        void setOnOff(PlayerRecord &player, const char *value, SetCommandRuntime &runtime, std::uint16_t &flags,
                      std::uint16_t mask, bool onSetsBit, std::string_view onText, std::string_view offText,
                      std::string_view invalidText)
        {
            (void)player;
            if (matches(runtime, value, "On"))
            {
                if (onSetsBit)
                {
                    flags |= mask;
                }
                else
                {
                    flags = static_cast<std::uint16_t>(flags & ~mask);
                }
                tell(runtime, onText);
            }
            else if (matches(runtime, value, "Off"))
            {
                if (onSetsBit)
                {
                    flags = static_cast<std::uint16_t>(flags & ~mask);
                }
                else
                {
                    flags |= mask;
                }
                tell(runtime, offText);
            }
            else
            {
                tell(runtime, invalidText);
            }
        }

        void setGossip(PlayerRecord &player, const char *value, SetCommandRuntime &runtime)
        {
            // The DLL tests OFF before ON for these two channel settings.
            if (matches(runtime, value, "Off"))
            {
                player.flagsAt7D4 |= 0x0002u;
                tell(runtime, "You will no longer receive gossip messages.\r");
            }
            else if (matches(runtime, value, "On"))
            {
                player.flagsAt7D4 &= 0xfffdu;
                tell(runtime, "You will now receive gossip messages.\r");
            }
            else
            {
                tell(runtime, "Valid gossip options: ON, OFF\r");
            }
        }

        void setAuction(PlayerRecord &player, const char *value, SetCommandRuntime &runtime)
        {
            if (matches(runtime, value, "Off"))
            {
                player.flagsAt7D4 |= 0x0004u;
                tell(runtime, "You will no longer receive auction messages.\r");
            }
            else if (matches(runtime, value, "On"))
            {
                player.flagsAt7D4 &= 0xfffbu;
                tell(runtime, "You will now receive auction messages.\r");
            }
            else
            {
                tell(runtime, "Valid auction options: ON, OFF\r");
            }
        }

        void setResponses(PlayerRecord &player, const char *value, SetCommandRuntime &runtime)
        {
            if (matches(runtime, value, "brief"))
            {
                player.flagsAt700 |= 0x0100u;
                tell(runtime, "Responses to talking will be brief now.\r");
            }
            else if (matches(runtime, value, "verbose"))
            {
                player.flagsAt700 &= 0xfeffu;
                tell(runtime, "Responses to talking will be verbose now.\r");
            }
            else
            {
                // TODO: fix (native behavior): this response setting labels itself as
                // an interrupt option in the original string table.
                tell(runtime, "Valid interrupt options: BRIEF, VERBOSE\r");
            }
        }

        void setReceive(PlayerRecord &player, const char *value, SetCommandRuntime &runtime)
        {
            if (matches(runtime, value, "On"))
            {
                player.flagsAt700 &= 0xfff7u;
                tell(runtime, "You will now accept items/currency from other players.\r");
            }
            else if (matches(runtime, value, "Off"))
            {
                player.flagsAt700 |= 0x0008u;
                tell(runtime, "You will refuse any gifts from other players.\r");
            }
            else
            {
                // TODO: fix (native behavior): the RECEIVE error reuses the INTERRUPT
                // validation string.
                tell(runtime, "Valid interrupt options: ON, OFF\r");
            }
        }

        void setGang(PlayerRecord &player, const char *value, SetCommandRuntime &runtime)
        {
            if (matches(runtime, value, "online"))
            {
                player.flagsAt7D4 |= 0x0008u;
                tell(runtime, "You will now only see online gang members.\r");
            }
            else if (matches(runtime, value, "all"))
            {
                player.flagsAt7D4 &= 0xfff7u;
                tell(runtime, "You will now see all gang members.\r");
            }
            else
            {
                tell(runtime, "Valid gang options: Online, All\r");
            }
        }

        void setPalette(PlayerRecord &player, const char *value, SetCommandRuntime &runtime)
        {
            for (std::uint8_t palette = 0; palette < 4; ++palette)
            {
                const auto text = std::to_string(palette);
                if (!matches(runtime, value, text.c_str()))
                {
                    continue;
                }
                player.colourModeAt7D0 = palette;
                runtime.append("You will now use colour palette number " + text +
                               ".\r"); // one native string per palette
                runtime.tell_user(runtime.currentUser());
                return;
            }
            tell(runtime, "Valid palettes are: 0, 1, 2, 3\r");
        }

        void setPage(PlayerRecord &player, const char *value, SetCommandRuntime &runtime)
        {
            if (matches(runtime, value, "On") || matches(runtime, value, "Ok"))
            {
                player.pagingEnabledAt6E1 = 1;
                tell(runtime, "Paging is now set to Ok.\r");
            }
            else if (matches(runtime, value, "Off"))
            {
                player.pagingEnabledAt6E1 = 0;
                tell(runtime, "Paging is now set to Off.\r");
            }
            else
            {
                tell(runtime, "Valid page options: ON/OK, OFF\r");
            }
        }

        void setStatline(const char *value, SetCommandRuntime &runtime)
        {
            const int user = runtime.currentUser();
            if (matches(runtime, value, "On"))
            {
                set_statline_mode(user, 1, runtime);
            }
            else if (matches(runtime, value, "Off"))
            {
                set_statline_mode(user, 0, runtime);
            }
            else if (matches(runtime, value, "Full"))
            {
                set_statline_mode(user, 2, runtime);
            }
            else
            {
                tell(runtime, "Valid statline options: ON, OFF, FULL, CUSTOM xxx, FULL CUSTOM xxx\r");
            }
        }

        void setFollow(PlayerRecord &player, const char *value, SetCommandRuntime &runtime)
        {
            if (matches(runtime, value, "blind"))
            {
                player.flagsAt700 |= 0x0001u;
                tell(runtime, "You will only see the fact that you have moved when following.\r");
            }
            else if (matches(runtime, value, "normal"))
            {
                player.flagsAt700 &= 0xfffeu;
                tell(runtime, "You will see your normal room descriptions when following.\r");
            }
            else
            {
                tell(runtime, "Valid follow options: BLIND, NORMAL\r");
            }
        }

        void setTalk(const char *value, SetCommandRuntime &runtime, const SetCommandSettings &settings)
        {
            const int user = runtime.currentUser();
            if (matches(runtime, value, "fast"))
            {
                set_talk_mode(user, 1, runtime);
                tell(runtime, "Anything you type which is not recognized will be sent to the room.\r");
            }
            else if (matches(runtime, value, "slow"))
            {
                set_talk_mode(user, 0, runtime);
                // One native prf with %c.
                runtime.append(std::string("To talk to the room, you must begin your line with a ") +
                               settings.roomSpeechPrefix + "\r");
                runtime.tell_user(user);
            }
            else
            {
                tell(runtime, "Valid talk options: FAST, SLOW\r");
            }
        }

        void handleExplicit(PlayerRecord &player, const char *option, const char *value,
                            GenericRecordStore &permanentStore, const CurrencyNames &currencyNames,
                            SetCommandRuntime &runtime, const SetCommandSettings &settings)
        {
            if (matches(runtime, option, "maxpages"))
            {
                setLimit(player.maximumPagesAt6FE, value, "Maxpages set to ", runtime);
            }
            else if (matches(runtime, option, "maxgossip"))
            {
                setLimit(player.messageLimit2At702, value, "Max gossips set to ", runtime);
            }
            else if (matches(runtime, option, "maxauction"))
            {
                setLimit(player.messageLimit4At703, value, "Max auctions set to ", runtime);
            }
            else if (matches(runtime, option, "gender"))
            {
                setGender(player, value, permanentStore, currencyNames, runtime, settings);
            }
            else if (matches(runtime, option, "style"))
            {
                setStyle(player, value, runtime);
            }
            else if (matches(runtime, option, "interrupt"))
            {
                setOnOff(player, value, runtime, player.flagsAt700, 0x0002u, true,
                         "PVP Combat will now interrupt your typing and output.\r",
                         "PVP Combat will be displayed as normal messages.\r", "Valid interrupt options: ON, OFF\r");
            }
            else if (matches(runtime, option, "gossip"))
            {
                setGossip(player, value, runtime);
            }
            else if (matches(runtime, option, "auction"))
            {
                setAuction(player, value, runtime);
            }
            else if (matches(runtime, option, "keep"))
            {
                setKeep(player, value, runtime, settings);
            }
            else if (matches(runtime, option, "responses"))
            {
                setResponses(player, value, runtime);
            }
            else if (matches(runtime, option, "messages"))
            {
                setMessages(player, value, runtime);
            }
            else if (matches(runtime, option, "receive"))
            {
                setReceive(player, value, runtime);
            }
            else if (matches(runtime, option, "warning"))
            {
                setOnOff(player, value, runtime, player.flagsAt700, 0x0010u, true,
                         "You will now be warned and stopped from doing most evil actions.\r",
                         "You will no longer be stopped from performing evil actions.\r",
                         "Valid warning options: ON, OFF\r");
            }
            else if (matches(runtime, option, "gang"))
            {
                setGang(player, value, runtime);
            }
            else if (matches(runtime, option, "telepath"))
            {
                setOnOff(player, value, runtime, player.flagsAt700, 0x0020u, false,
                         "Telepaths will no longer be blocked.\r", "Future telepaths will be blocked.\r",
                         "Valid telepath options: ON, OFF\r");
            }
            else if (matches(runtime, option, "palette"))
            {
                setPalette(player, value, runtime);
            }
            else if (matches(runtime, option, "entrances"))
            {
                setOnOff(player, value, runtime, player.flagsAt7D4, 0x0001u, false,
                         "You will now see game broadcasts such as user entrances and exits.\r",
                         "You will no longer see game broadcasts such as user entrances and exits.\r",
                         "Valid entrance options: ON, OFF\r");
            }
            else if (matches(runtime, option, "page"))
            {
                setPage(player, value, runtime);
            }
            else if (matches(runtime, option, "statline"))
            {
                setStatline(value, runtime);
            }
            else if (matches(runtime, option, "follow"))
            {
                setFollow(player, value, runtime);
            }
            else if (matches(runtime, option, "speech") || matches(runtime, option, "talk"))
            {
                setTalk(value, runtime, settings);
            }
            // TODO: fix (native behavior): an unknown three-argument SET command is
            // silently reported as handled rather than returning zero or showing help.
        }

        void saveCustomStatline(PlayerRecord &player, std::size_t argumentIndex, std::uint8_t mode,
                                GenericRecordStore &permanentStore, SetCommandRuntime &runtime,
                                const SetCommandSettings &settings)
        {
            const int user = runtime.currentUser();
            set_statline_mode(user, mode, runtime);
            runtime.rstrin();
            auto *text = runtime.mutableArgument(argumentIndex);
            if (std::strlen(text) > 60)
            {
                text[60] = '\0';
            }
            runtime.setCustomStatline(user, text);
            const bool includeExperience = (player.flagsAt700 & 0x0400u) != 0 && settings.keepExperienceEnabled;
            runtime.savePermanentInfo(user, includeExperience, permanentStore);
        }

        void handleLongForm(PlayerRecord &player, GenericRecordStore &permanentStore, SetCommandRuntime &runtime,
                            const SetCommandSettings &settings)
        {
            if (!matches(runtime, runtime.argument(1), "statline"))
            {
                return;
            }
            const auto count = runtime.argumentCount();
            if (count > 4 && matches(runtime, runtime.argument(2), "full"))
            {
                if (matches(runtime, runtime.argument(3), "custom"))
                {
                    saveCustomStatline(player, 4, 4, permanentStore, runtime, settings);
                }
                return;
            }
            if (matches(runtime, runtime.argument(2), "custom"))
            {
                saveCustomStatline(player, 3, 3, permanentStore, runtime, settings);
            }
        }

    } // namespace

    // 00458b60.
    std::uint32_t cmd_set(PlayerRecord *player, GenericRecordStore &permanentStore, const CurrencyNames &currencyNames,
                          SetCommandRuntime &runtime, SetCommandSettings settings)
    {
        if (!player)
        {
            return 0;
        }

        const int count = runtime.argumentCount();
        if (count == 2)
        {
            std::uint32_t result = 1;
            if (!handleToggle(*player, runtime.argument(1), runtime, settings, result))
            {
                return 0;
            }
            return result;
        }
        if (count == 3)
        {
            handleExplicit(*player, runtime.argument(1), runtime.argument(2), permanentStore, currencyNames, runtime,
                           settings);
            return 1;
        }
        if (count < 4)
        {
            tell(runtime, validSetOptions);
            return 1;
        }

        handleLongForm(*player, permanentStore, runtime, settings);
        return 1;
    }

} // namespace wccmmud
