#include "execute_input_methods.hpp"
#include "direction_aliases.hpp"

#include "player_methods.hpp"
#include "support_methods.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view kClearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view kBrightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr std::string_view kGreen = "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr std::string_view kWhite = "\x1b[[\x1b[0;37m| \b \b \b \b]";

        constexpr std::array<std::size_t, 10> kOppositeDirection{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};

        bool showBufferStatistics(ExecuteInputRuntime &runtime)
        {
            return runtime.bufferDiagnosticsEnabled() && runtime.diagnosticMode(runtime.currentUser()) == 3;
        }

        void finishNormalInput(ExecuteInputRuntime &runtime)
        {
            runtime.resetMessageBank();
            if (showBufferStatistics(runtime))
            {
                runtime.displayBufferStatistics();
            }
        }

        void promptAndTell(ExecuteInputRuntime &runtime)
        {
            runtime.prfPrompt(runtime.currentUser());
            runtime.tell_user(runtime.currentUser());
        }

        void clearMovementState(PlayerRecord &player)
        {
            player.flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
            player.movementBlockAt5F6 = 0;
        }

        bool matchesMessage(const MessageRecord &message, ExecuteInputRuntime &runtime)
        {
            return runtime.sameas(runtime.input(), message.line1) != 0 ||
                   runtime.sameas(runtime.input(), message.line2) != 0 ||
                   runtime.sameas(runtime.input(), message.line3) != 0;
        }

        std::string playerSpeech(int user, const char *speech, ExecuteInputRuntime &runtime)
        {
            return std::string(get_player_name(user, runtime)) + " says \"" + speech + "\"\r";
        }

        std::string sourceYell(int user, const char *speech, ExecuteInputRuntime &runtime)
        {
            return std::string("From ") + get_player_name(user, runtime) + " (Yelling): \"" + speech + "\"\r";
        }

    } // namespace

    // 0045003c. The ordering here follows the native dispatcher: named commands,
    // text exits, room scripts, spellbook fallback, WCCACTS2 actions, then speech.
    std::uint32_t execute_input(std::uint8_t pending, MultipleOptions &options, const ExecuteInputSettings &settings,
                                ExecuteInputFrameResidue frame, ExecuteInputRuntime &runtime)
    {
        runtime.updateDiagnosticDisplay(2);
        if (runtime.bufferDiagnosticsEnabled() && pending && runtime.diagnosticMode(runtime.currentUser()) == 3)
        {
            runtime.clearStatistics();
        }

        runtime.hostInputTransition(runtime.currentUser(), 0, 0x13);
        auto *player = runtime.get_player(runtime.currentUser());
        if (!player)
        {
            runtime.internalError("playing", runtime.currentUser());
            return 0;
        }

        runtime.clearRuntimeInputBits(runtime.currentUser(), 0x20u);
        runtime.setOptionMessageBank();

        if ((player->flagsAt6F4 & 0x0008u) != 0)
        {
            if ((runtime.hostUserFlags() & 0x02u) == 0)
            {
                if (runtime.argumentCount() == 0 || runtime.sameas(runtime.argument(0), "break") == 0)
                {
                    runtime.append("You may not perform any commands while waiting to exit!\r");
                    runtime.tell_user(runtime.currentUser());
                }
                else
                {
                    if (!runtime.pendingCommands(runtime.currentUser()))
                    {
                        runtime.echoNoInput(runtime.currentUser());
                    }
                    runtime.stopUsersExit(runtime.currentUser());
                }
            }
            runtime.resetMessageBank();
            return 1;
        }

        if (!pending)
        {
            if (player->delay != 0 || runtime.pendingCommands(runtime.currentUser()))
            {
                runtime.addDelayedCommand();
                runtime.resetMessageBank();
                return 1;
            }
            if (showBufferStatistics(runtime))
            {
                runtime.clearStatistics();
            }
        }

        if (runtime.argumentCount() == 0)
        {
            if ((player->statlineModeAt5F5 == 2 || player->statlineModeAt5F5 == 4) &&
                (runtime.hostUserFlags() & 0x02u) == 0)
            {
                runtime.displayRoomDescription(runtime.currentUser(), false, false, -1);
            }
            promptAndTell(runtime);
            finishNormalInput(runtime);
            return 1;
        }

        // The native one-character quit alias is "x" at 004886ab.
        if (runtime.sameas(runtime.argument(0), "x") != 0)
        {
            if (runtime.cmdQuit(*player) == 1)
            {
                promptAndTell(runtime);
            }
            finishNormalInput(runtime);
            return 1;
        }

        if (runtime.checkConfusion(runtime.currentUser(), *player))
        {
            const bool diagnosticSysop =
                runtime.bufferDiagnosticsEnabled() && runtime.sameto(runtime.argument(0), "sysop") != 0;
            if (!diagnosticSysop)
            {
                finishNormalInput(runtime);
                return 1;
            }
        }

        reset_multiple_options(options);
        const auto commandResult = runtime.handleCommands(options);
        if (commandResult == 2)
        {
            finishNormalInput(runtime);
            return 1;
        }
        if (commandResult != 0)
        {
            promptAndTell(runtime);
            finishNormalInput(runtime);
            return 1;
        }

        runtime.restoreInput();
        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (room && player->healthAtB0 > 0)
        {
            for (std::size_t direction = 0; direction < 10; ++direction)
            {
                if (room->exitRooms[direction] == 0)
                {
                    continue;
                }

                if (room->exitTypes[direction] == 10)
                {
                    const auto *message = runtime.getMessageData(room->exitParameters[direction]);
                    if (message && matchesMessage(*message, runtime))
                    {
                        if ((player->flagsAt7C8 & 0x0020u) != 0)
                        {
                            runtime.append("You can't seem to move anywhere!\r");
                            runtime.tell_user(runtime.currentUser());
                        }
                        else if ((player->flagsAt7C8 & 0x0200u) != 0)
                        {
                            runtime.append("You are too stunned to move anywhere!\r");
                            runtime.tell_user(runtime.currentUser());
                        }
                        else
                        {
                            clearMovementState(*player);
                            runtime.moveUser(runtime.currentUser(), static_cast<std::int32_t>(direction), 4);
                        }
                        finishNormalInput(runtime);
                        return 1;
                    }
                }
                else if (room->exitTypes[direction] == 12)
                {
                    const auto *message = runtime.getMessageData(room->exitParameters[direction]);
                    if (!message || !matchesMessage(*message, runtime))
                    {
                        continue;
                    }

                    const auto requiredItem = room->exitMessages[direction];
                    if (requiredItem != 0)
                    {
                        const auto *required = runtime.get_item_data(requiredItem);
                        if (!required)
                        {
                            continue;
                        }

                        // TODO: fix (native behavior): strcpy copies the DAT item
                        // name into a 32-byte stack buffer without a length check.
                        char itemName[32];
                        std::strcpy(itemName, required->name);
                        std::int32_t uses = 0;
                        int matchedWords = 0;
                        std::uint8_t slot = 0;
                        auto *carried = const_cast<ItemRecord *>(
                            find_item_in_inventory(runtime.currentUser(), itemName, &uses, &matchedWords, &slot,
                                                   frame.requiredItemMatchCount_, 0, options, runtime));
                        terminate_multiple_matches(1, options, runtime);
                        if (!carried)
                        {
                            continue;
                        }
                        (void)runtime.deductItemCharge(runtime.currentUser(), carried, uses);
                    }

                    auto *destination = runtime.get_room_data(room->exitRooms[direction], room->mapNumber);
                    if (!destination)
                    {
                        continue;
                    }
                    const auto encoded = static_cast<std::int16_t>(room->exitStates[direction]);
                    runtime.performExitAction(destination, room->exitVisibilityAt3B0[direction], encoded / 10,
                                              encoded % 10);
                    // perform_exit_action owns its prompt/message-bank completion.
                    return 1;
                }
            }

            if (room->specialCommandText != 0 &&
                runtime.performSpecialCommand(runtime.currentUser(), room->specialCommandText))
            {
                promptAndTell(runtime);
                finishNormalInput(runtime);
                return 1;
            }
        }

        int spellMatches = 0;
        if (player->healthAtB0 > 0 && (player->flagsAt6F4 & 0x0800u) == 0)
        {
            int spellWords = 0;
            const auto *spell = find_spell_in_spellbook(runtime.currentUser(), runtime.input(), &spellWords, false,
                                                        &spellMatches, runtime, runtime, runtime, options, runtime);
            if (spell)
            {
                terminate_multiple_matches(1, options, runtime);
                const auto *profession = runtime.get_class_data(player->classId);
                if (profession)
                {
                    const std::uint32_t command = profession->magicType == 5 ? 0x6cu : 0x1fu;
                    if (runtime.cmdCast(player, command, 0, options) != 0)
                    {
                        promptAndTell(runtime);
                        finishNormalInput(runtime);
                        return 1;
                    }
                }
            }
        }
        // The DLL always terminates the option list here, including after the
        // successful lookup path already terminated it once.
        terminate_multiple_matches(1, options, runtime);

        if ((player->flagsAt6F4 & 0x0100u) != 0)
        {
            runtime.update_dynamic_stats(player);
            runtime.append(kBrightRed);
            runtime.append("You cannot speak!\r");
            promptAndTell(runtime);
            finishNormalInput(runtime);
            return 1;
        }

        if (settings.profanityFilterEnabled && runtime.profane(runtime.input()))
        {
            runtime.append(kClearLine);
            runtime.append("You are using too much profanity - your message is not sent.\r");
            promptAndTell(runtime);
            finishNormalInput(runtime);
            return 1;
        }

        if (runtime.handleLjnActions(options) != 0)
        {
            // TODO: fix (native behavior): this is the one successful input branch
            // that omits rstmbk; only the optional statistics call follows it.
            if (showBufferStatistics(runtime))
            {
                runtime.displayBufferStatistics();
            }
            return 1;
        }

        char *spoken = runtime.input();
        std::uint32_t recipients = 0;
        const auto talkMode = get_talk_mode(runtime.currentUser(), runtime);
        const auto first = static_cast<std::uint8_t>(runtime.input()[0]);
        const bool say = (talkMode != 0 && first != settings.yellPrefix && first != '/') || first == settings.sayPrefix;

        if (say)
        {
            clearMovementState(*player);
            runtime.append(kClearLine);
            runtime.append(kGreen);
            spoken = runtime.input();
            if (static_cast<std::uint8_t>(spoken[0]) == settings.sayPrefix)
            {
                ++spoken;
            }
            runtime.append(playerSpeech(runtime.currentUser(), spoken, runtime));
            recipients =
                runtime.tellRoom(player->mapNumber, player->roomNumber, runtime.currentUser(), -1, 0, 1, 1, 0xff);
        }
        else if (first == settings.yellPrefix)
        {
            clearMovementState(*player);
            runtime.append(kClearLine);
            runtime.append(kGreen);
            spoken = runtime.input() + 1;
            runtime.append(sourceYell(runtime.currentUser(), spoken, runtime));
            if (room)
            {
                recipients =
                    runtime.tellRoom(room->mapNumber, room->roomNumber, runtime.currentUser(), -1, 0, 1, 1, 0xff);
                for (std::size_t direction = 0; direction < 10; ++direction)
                {
                    if (room->exitRooms[direction] == 0)
                    {
                        continue;
                    }
                    runtime.append(kClearLine);
                    runtime.append(kGreen);
                    const auto reverse = kOppositeDirection[direction];
                    if (reverse == 8)
                    {
                        runtime.append(std::string("Someone yells from above \"") + (runtime.input() + 1) + "\"\r");
                    }
                    else if (reverse == 9)
                    {
                        runtime.append(std::string("Someone yells from below \"") + (runtime.input() + 1) + "\"\r");
                    }
                    else
                    {
                        runtime.append(std::string("Someone yells from the ") + std::string(direction_name(reverse)) +
                                       " \"" + (runtime.input() + 1) + "\"\r");
                    }
                    recipients |= runtime.tellRoom(room->mapNumber, room->exitRooms[direction], runtime.currentUser(),
                                                   -1, 0, 1, 1, 0xff);
                }
            }
        }

        if (get_talk_mode(runtime.currentUser(), runtime) == 0 && recipients == 0)
        {
            runtime.append(kWhite);
            runtime.append("Your command had no effect.\r");
        }
        else
        {
            clearMovementState(*player);
            runtime.append(kGreen);
            if ((player->flagsAt700 & 0x0100u) != 0)
            {
                runtime.append("Well Spoken...\r");
            }
            else
            {
                const char *verb =
                    static_cast<std::uint8_t>(runtime.input()[0]) == settings.yellPrefix ? "yell" : "say";
                runtime.append(std::string("You ") + verb + " \"" + spoken + "\"\r");
            }
        }

        promptAndTell(runtime);
        finishNormalInput(runtime);
        return 1;
    }

} // namespace wccmmud
