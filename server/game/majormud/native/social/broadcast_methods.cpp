#include "broadcast_methods.hpp"

namespace wccmmud
{
    namespace
    {

        void sendBufferedMessage(int user, const PlayerRecord &player, bool includePrompt, std::uint8_t colourCategory,
                                 std::size_t outputMark, BroadcastRuntime &runtime)
        {
            if (includePrompt)
            {
                runtime.prfPrompt(user);
            }
            if (static_cast<std::int32_t>(colourCategory) <= runtime.maximumColourCategory())
            {
                runtime.transmit(user, runtime.colourSequence(colourCategory, player.colourModeAt7D0));
            }
            runtime.tell_user(user);
            runtime.rewindOutput(outputMark);
        }

        bool passesGameMessageThrottle(PlayerRecord &player, std::uint32_t blockedPlayerFlags)
        {
            if (blockedPlayerFlags == 2)
            {
                if (player.messageCount2At704 > player.messageLimit2At702)
                {
                    return false;
                }
                ++player.messageCount2At704;
            }
            else if (blockedPlayerFlags == 4)
            {
                if (player.messageCount4At705 > player.messageLimit4At703)
                {
                    return false;
                }
                ++player.messageCount4At705;
            }
            return true;
        }

        bool passesRoomVisibility(const PlayerRecord &player, std::uint8_t visibilityClass)
        {
            if (visibilityClass == 0)
            {
                return true;
            }
            if (visibilityClass <= 10)
            {
                return player.visibilityLevelAt722 <= 10;
            }
            return visibilityClass <= 20 && player.visibilityLevelAt722 == 0;
        }

    } // namespace

    // 0046aef1.
    int tell_game(int excludedUser, std::uint32_t blockedPlayerFlags, bool includePrompt, std::uint8_t colourCategory,
                  BroadcastRuntime &runtime)
    {
        int recipients = 0;
        const auto outputMark = runtime.markOutput();
        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, runtime) || user == excludedUser)
            {
                continue;
            }
            auto *player = runtime.get_player(user);
            if (!player ||
                (static_cast<std::int32_t>(static_cast<std::int16_t>(player->flagsAt7D4)) & blockedPlayerFlags) != 0 ||
                !passesGameMessageThrottle(*player, blockedPlayerFlags))
            {
                continue;
            }
            sendBufferedMessage(user, *player, includePrompt, colourCategory, outputMark, runtime);
            ++recipients;
        }
        runtime.clrprf();
        return recipients;
    }

    // 0046b010.
    int tell_room(std::uint32_t map, std::uint32_t room, int excludedUser1, int excludedUser2,
                  std::uint8_t visibilityClass, bool includeBlind, bool includePrompt, std::uint8_t colourCategory,
                  BroadcastRuntime &runtime)
    {
        int unblockedRecipients = 0;
        const auto outputMark = runtime.markOutput();
        for (int user = 0; user < runtime.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, runtime) || user == excludedUser1 || user == excludedUser2)
            {
                continue;
            }
            auto *player = runtime.get_player(user);
            if (!player || player->roomNumber != room || player->mapNumber != map ||
                (!includeBlind && (player->flagsAt6F4 & 0x1000U) != 0) ||
                !passesRoomVisibility(*player, visibilityClass))
            {
                continue;
            }
            sendBufferedMessage(user, *player, includePrompt, colourCategory, outputMark, runtime);
            if (player->movementBlockAt5F6 == 0)
            {
                ++unblockedRecipients;
            }
        }
        runtime.clrprf();
        return unblockedRecipients;
    }

} // namespace wccmmud
