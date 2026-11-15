#pragma once

#include "game_methods.hpp"
#include "command_methods.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace wccmmud
{

    class BroadcastRuntime : public GameSessions, public PlayerRecords, public BufferedGameOutput
    {
        public:
            // markOutput/rewindOutput expose the native saved prfptr. Rewind must also
            // write a NUL at the restored cursor.
            virtual std::size_t markOutput() const = 0;
            virtual void rewindOutput(std::size_t mark) = 0;
            virtual void prfPrompt(int user) = 0;
            virtual std::int32_t maximumColourCategory() const = 0;
            virtual std::string_view colourSequence(std::uint8_t category, std::uint8_t playerMode) const = 0;
            virtual void transmit(int user, std::string_view bytes) = 0;
    };

    int tell_game(int excludedUser, std::uint32_t blockedPlayerFlags, bool includePrompt, std::uint8_t colourCategory,
                  BroadcastRuntime &runtime);

    int tell_room(std::uint32_t map, std::uint32_t room, int excludedUser1, int excludedUser2,
                  std::uint8_t visibilityClass, bool includeBlind, bool includePrompt, std::uint8_t colourCategory,
                  BroadcastRuntime &runtime);

} // namespace wccmmud
