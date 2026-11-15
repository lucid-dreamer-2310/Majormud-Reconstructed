#pragma once

#include "character_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    class LongTextRuntime : public RoomBroadcast
    {
        public:
            virtual void configurePagination(int user, int first, int second, int third, std::string_view prompt) = 0;
            virtual void setTerminalTextSwitch(int user, int value) = 0;
            // The DLL passes decoded text as prf's format string when substitution is
            // non-null. Keeping that operation in the host adapter preserves its rules.
            virtual void appendFormattedLongText(std::string_view format, const char *substitution) = 0;
            virtual char lastOutputByte() const = 0;
    };

    std::uint32_t display_LONG_text(std::uint32_t blockNumber, const char *substitution, TextBlockTable &blocks,
                                    LongTextRuntime &runtime);

    // Native argument order is room, map, block, substitution.
    std::uint32_t display_LONG_text_to_room(std::uint32_t room, std::uint32_t map, std::uint32_t blockNumber,
                                            const char *substitution, TextBlockTable &blocks, LongTextRuntime &runtime);

} // namespace wccmmud
