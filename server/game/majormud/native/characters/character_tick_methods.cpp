#include "character_tick_methods.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        std::int16_t signedWord(std::uint16_t bits)
        {
            return bits <= 0x7fffu ? static_cast<std::int16_t>(bits)
                                   : static_cast<std::int16_t>(static_cast<std::int32_t>(bits) - 0x10000);
        }

        std::int32_t signedDword(std::uint32_t bits)
        {
            return bits <= 0x7fffffffu ? static_cast<std::int32_t>(bits)
                                       : static_cast<std::int32_t>(static_cast<std::int64_t>(bits) - 0x100000000ll);
        }

        std::int8_t signedByte(std::uint8_t bits)
        {
            return bits <= 0x7fu ? static_cast<std::int8_t>(bits)
                                 : static_cast<std::int8_t>(static_cast<std::int16_t>(bits) - 0x100);
        }

        void addSignedWord(std::int16_t &value, std::int32_t amount)
        {
            const auto bits = static_cast<std::uint16_t>(value);
            const auto sum =
                static_cast<std::uint16_t>(static_cast<std::uint32_t>(bits) + static_cast<std::uint32_t>(amount));
            value = signedWord(sum);
        }

        std::string_view characterName(const PlayerRecord &player)
        {
            std::size_t length = 0;
            while (length < sizeof player.name && player.name[length] != '\0')
            {
                ++length;
            }
            return {player.name, length};
        }

        constexpr std::string_view erasePromptPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view dazePromptPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                      "\x1b[[\x1b[0;33m| \b \b \b \b]";

        void sendRestRecovery(int user, PlayerRecord &player, CharacterTickRuntime &runtime)
        {
            // +0x6f5 bit 2 is the high byte of flagsAt6F4 (the REST state).
            if ((player.flagsAt6F4 & 0x0400u) == 0)
            {
                return;
            }

            player.restTickCounterAt7B2 = static_cast<std::uint8_t>(player.restTickCounterAt7B2 + 1u);
            if (player.restTickCounterAt7B2 <= 20)
            {
                return;
            }
            player.restTickCounterAt7B2 = 0;

            const auto maximumHitPoints = signedWord(player.maximumHitPoints);
            if (player.healthAtB0 != maximumHitPoints)
            {
                const auto numerator = (static_cast<std::uint32_t>(player.level) + 20u) *
                                       static_cast<std::uint32_t>(player.effectiveHealth);
                // IMUL's low 32 bits feed CDQ/IDIV in the original instructions.
                auto recovery = signedDword(numerator) / 750;
                if (recovery < 2)
                {
                    recovery = 1;
                }
                recovery *= 3;

                const auto dynamic = signedWord(player.dynamicAt7D8);
                if (dynamic != 0)
                {
                    const auto scaledBits =
                        static_cast<std::uint32_t>(dynamic + 100) * static_cast<std::uint32_t>(recovery);
                    recovery = signedDword(scaledBits) / 100;
                }

                if (player.healthAtB0 < maximumHitPoints)
                {
                    if (runtime.diagnosticsEnabled(runtime.currentUser()))
                    {
                        runtime.append("RESTING - REST REGEN " + std::to_string(recovery) + ".\r");
                        runtime.tell_user(runtime.currentUser());
                    }
                    addSignedWord(player.healthAtB0, recovery);
                }
                if (signedWord(static_cast<std::uint16_t>(player.healthAtB0)) > maximumHitPoints)
                {
                    player.healthAtB0 = maximumHitPoints;
                }
                if (player.healthAtB0 > 0)
                {
                    player.aidRecoveryAt6A8 = 0;
                }
            }

            runtime.prf_prompt(user);
            runtime.tell_user(user);
            runtime.clrprf();
        }

        void sendMeditationWakeMessage(CharacterTickRuntime &runtime)
        {
            runtime.append(erasePromptPrefix);
            runtime.append("You awake from deep meditation feeling stronger!\r");
            runtime.tell_user(runtime.currentUser());
        }

        void sendMeditationRecovery(int user, PlayerRecord &player, CharacterTickRuntime &runtime)
        {
            if ((player.flagsAt7C8 & 0x0100u) == 0)
            {
                return;
            }

            player.meditationTickCounterAt7EB = static_cast<std::uint8_t>(player.meditationTickCounterAt7EB + 1u);
            if (player.meditationTickCounterAt7EB <= 14)
            {
                return;
            }
            player.meditationTickCounterAt7EB = 0;

            const auto maximumMana = player.maximumMana;
            bool wake = false;
            if (player.currentMana < maximumMana)
            {
                if ((player.flagsAt7C8 & 0x0100u) != 0)
                {
                    const auto *characterClass = runtime.get_class_data(player.classId);
                    if (characterClass)
                    {
                        std::uint32_t statistic = 0;
                        switch (characterClass->magicType)
                        {
                        case 1:
                            statistic = player.effectiveIntellect;
                            break;
                        case 2:
                            statistic = player.effectiveWillpower;
                            break;
                        case 3:
                            statistic =
                                (static_cast<std::uint32_t>(player.effectiveWillpower) + player.effectiveIntellect) /
                                2u;
                            break;
                        case 4:
                            statistic = player.effectiveCharm;
                            break;
                        default:
                            break;
                        }

                        // The two IMUL instructions keep their low 32-bit results;
                        // CDQ/IDIV then interprets the final product as signed.
                        std::uint32_t product = (static_cast<std::uint32_t>(player.level) + 20u) * statistic;
                        product *=
                            static_cast<std::uint32_t>(static_cast<std::int32_t>(characterClass->magicLevel) + 2);
                        auto recovery = signedDword(product) / 1650;
                        if (characterClass->magicType == 5)
                        {
                            recovery = 1;
                        }

                        addSignedWord(player.currentMana, recovery);
                        if (player.currentMana < 0)
                        {
                            player.currentMana = 0;
                        }
                        if (player.currentMana > static_cast<std::int32_t>(maximumMana))
                        {
                            player.currentMana = signedWord(maximumMana);
                        }

                        if (runtime.diagnosticsEnabled(runtime.currentUser()))
                        {
                            runtime.append("MEDITATE - MANA REGEN " + std::to_string(recovery) + ".\r");
                            runtime.tell_user(runtime.currentUser());
                        }
                    }

                    // This post-lookup comparison is a separate native branch.
                    wake = player.currentMana >= static_cast<std::int32_t>(maximumMana);
                }
                else
                {
                    wake = true;
                }
            }
            else
            {
                wake = true;
            }

            if (wake)
            {
                player.currentMana = signedWord(maximumMana);
                player.flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
                sendMeditationWakeMessage(runtime);
            }

            runtime.prf_prompt(user);
            runtime.tell_user(user);
            runtime.clrprf();
        }

        void sendDazeRecovery(PlayerRecord &player, CharacterTickRuntime &runtime)
        {
            if ((player.flagsAt7C8 & 0x0200u) == 0)
            {
                return;
            }

            const auto dazeBits = static_cast<std::uint8_t>(player.dazeCountdownAt7EA);
            player.dazeCountdownAt7EA = signedByte(static_cast<std::uint8_t>(dazeBits - 1u));
            if (player.dazeCountdownAt7EA != 0)
            {
                return;
            }

            player.flagsAt7C8 &= static_cast<std::uint16_t>(~0x0200u);
            runtime.append(dazePromptPrefix);
            runtime.append("Slightly dazed you get back onto your feet.\r");
            runtime.tell_user(runtime.currentUser());

            runtime.append(dazePromptPrefix);
            // One native prf: "Slightly dazed %s rises from the floor.\r".
            runtime.append("Slightly dazed " + std::string(characterName(player)) + " rises from the floor.\r");
            runtime.tell_room(player.mapNumber, player.roomNumber, runtime.currentUser(), -1, 0, 1, 1, 0xff);
        }

        void sendLogoutText(int user, CharacterTickRuntime &runtime)
        {
            runtime.set_game_message_bank();
            runtime.print_game_message(0x4e);
            runtime.append("\r\x1b[1;30m[\x1b[0mMAJORMUD\x1b[1;30m]\x1b[0m: ");
            runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
            runtime.tell_user(user);
        }

        void logoutAfterDelayedExit(int user, PlayerRecord &player, ActiveUserListState &userList,
                                    CharacterTickRuntime &runtime)
        {
            auto *room = runtime.get_room_data(player.roomNumber, player.mapNumber);
            if (room)
            {
                clear_search_flags(&player, room);
                if (room->returnRoomOnDisconnectAt570 != 0)
                {
                    player.roomNumber = room->returnRoomOnDisconnectAt570;
                }
            }

            runtime.cleanupWhenUserLeaves(user);
            runtime.save_player(user);
            runtime.stop_polling(user);
            runtime.leaveFullscreenHostMode(user);
            // The DLL passes a pointer to the empty C string at 0047fbd9. The adjacent
            // 0x5d byte is after its terminator and is not part of the transfer.
            runtime.transmit(user, std::string_view{});
            runtime.unpauseFullscreenUser();
            runtime.set_host_substate(user, 0x38);
            runtime.set_host_module(user, runtime.gameModule());
            sendLogoutText(user, runtime);

            if (runtime.logout_broadcast_allowed(user))
            {
                runtime.append(erasePromptPrefix);
                // One native prf: "%s just left the Realm.\r".
                runtime.append(std::string(characterName(player)) + " just left the Realm.\r");
                runtime.tell_game(user, 1, 1, 0xff);
            }

            runtime.clear_player(runtime.currentUser());
            runtime.reset_message_bank();
            runtime.rebuildActiveUserOrder(userList);
        }

        void moveFollowers(int user, PlayerRecord &leader, CharacterTickRuntime &runtime)
        {
            // The native loop only checks lower-numbered terminal slots.
            for (int follower = 0; follower < user; ++follower)
            {
                if (!is_active_game_user(follower, runtime))
                {
                    continue;
                }
                auto *candidate = runtime.get_player(follower);
                if (!candidate || candidate->followingUserAt6AA != user)
                {
                    continue;
                }
                if (candidate->healthAtB0 < 1)
                {
                    candidate->followingUserAt6AA = -1;
                }
                else if (!runtime.move_user(follower, leader.queuedExitAt6F6, 3))
                {
                    candidate->followingUserAt6AA = -1;
                }
            }
        }

        void processDelayedExit(int user, PlayerRecord &player, PendingCommands &pendingCommands,
                                ActiveUserListState &userList, CharacterTickRuntime &runtime)
        {
            runtime.unlock_user(user, 0);
            if (!commands_pending(user, pendingCommands))
            {
                runtime.echonu(user);
            }

            if (player.queuedExitAt6F6 == -1)
            {
                if ((player.flagsAt6F4 & 0x0008u) == 0)
                {
                    if (!commands_pending(user, pendingCommands))
                    {
                        runtime.prf_prompt(user);
                        runtime.tell_user(user);
                        runtime.clrprf();
                    }
                    else
                    {
                        runtime.executePendingCommand(user, pendingCommands);
                    }
                }
                else
                {
                    player.flagsAt6F4 &= static_cast<std::uint16_t>(~0x0008u);
                    logoutAfterDelayedExit(user, player, userList, runtime);
                }
                return;
            }

            bool moved = false;
            const auto destination = static_cast<std::int32_t>(player.queuedExitAt6F6);
            const int draggedUser = player.draggedUser;
            if ((player.flagsAt6F4 & 0x0002u) == 0 || runtime.terminalCount() <= draggedUser || draggedUser < 0 ||
                !is_active_game_user(draggedUser, runtime))
            {
                if ((player.flagsAt6F4 & 0x0004u) == 0)
                {
                    player.draggedUser = -1;
                    player.flagsAt6F4 &= static_cast<std::uint16_t>(~0x0002u);
                    moved = runtime.move_user(user, destination, 0);
                }
                else
                {
                    player.draggedUser = -1;
                    player.flagsAt6F4 &= static_cast<std::uint16_t>(~0x0002u);
                    moved = runtime.sneak_user(user, destination);
                }
            }
            else
            {
                moved = runtime.drag_user(user, draggedUser, destination);
            }

            runtime.prf_prompt(user);
            runtime.tell_user(user);
            runtime.clrprf();

            if (moved && user > 0)
            {
                moveFollowers(user, player, runtime);
            }
            player.queuedExitAt6F6 = -1;
            if (commands_pending(user, pendingCommands))
            {
                runtime.executePendingCommand(user, pendingCommands);
            }
        }

        void updateCommandsAndExit(int user, PlayerRecord &player, PendingCommands &pendingCommands,
                                   ActiveUserListState &userList, CharacterTickRuntime &runtime)
        {
            if (player.delay == 0)
            {
                if (commands_pending(user, pendingCommands))
                {
                    runtime.executePendingCommand(user, pendingCommands);
                }
                return;
            }

            player.delay = static_cast<std::uint8_t>(player.delay - 1u);
            if (player.delay == 0)
            {
                processDelayedExit(user, player, pendingCommands, userList, runtime);
            }
            else if ((player.flagsAt6F4 & 0x0008u) != 0)
            {
                runtime.append("...");
                runtime.tell_user(user);
            }
        }

    } // namespace

    // 00422b6b.
    void fast_update_character(int user, PendingCommands &pendingCommands, ActiveUserListState &userList,
                               CharacterTickRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        if (!player)
        {
            return;
        }

        const auto followedUser = player->followingUserAt6AA;
        if (followedUser != -1 && followedUser < runtime.terminalCount())
        {
            if (player->healthAtB0 < 1)
            {
                player->followingUserAt6AA = -1;
            }
            else if (!is_active_game_user(followedUser, runtime))
            {
                player->followingUserAt6AA = -1;
            }
            else
            {
                const int direction = runtime.directionPlayerTravelling(followedUser, user);
                if (direction != -1 && !runtime.move_user(user, static_cast<std::uint32_t>(direction), 3))
                {
                    player->followingUserAt6AA = -1;
                }
            }
        }

        sendRestRecovery(user, *player, runtime);
        sendMeditationRecovery(user, *player, runtime);
        sendDazeRecovery(*player, runtime);
        updateCommandsAndExit(user, *player, pendingCommands, userList, runtime);
    }

} // namespace wccmmud
