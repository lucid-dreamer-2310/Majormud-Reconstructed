#pragma once

#include "broadcast_methods.hpp"
#include "character_methods.hpp"

#include <cstddef>
#include <cstdint>

namespace wccmmud
{

    class ChatCommandRuntime : public BroadcastRuntime
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(std::size_t index) const = 0;
            virtual void rstrin() = 0;
            virtual bool gossipRestricted(int user) const = 0;
            virtual bool auctionRestricted(int user) const = 0;
            virtual bool profanityFilterEnabled() const = 0;
            virtual bool containsProfanity(const char *text) = 0;
    };

    bool cmd_gossip(PlayerRecord &player, ChatCommandRuntime &runtime);
    bool cmd_auction(PlayerRecord &player, ChatCommandRuntime &runtime);

    class PrivateMessageRuntime : public RoomBroadcast
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(std::size_t index) const = 0;
            virtual const char *input() const = 0;
            virtual void rstrin() = 0;
            virtual int terminalCount() const = 0;
            virtual int getUserNumber(const char *name, bool exact) = 0;
            virtual bool isUserForgotten(int recipient, int sender) = 0;
            virtual std::string_view userColourPrefix(std::uint8_t mode) const = 0;
            virtual void prfPrompt(int user) = 0;
    };

    bool cmd_whisper(PlayerRecord *player, PlayerRecords &players, PrivateMessageRuntime &runtime);
    bool cmd_direct_message(PlayerRecord *player, PlayerRecords &players, PrivateMessageRuntime &runtime);

} // namespace wccmmud
