#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    class VisibleExitDisplayFormatting
    {
        public:
            virtual ~VisibleExitDisplayFormatting() = default;
            // The DLL calls prf(message->line1, direction) with the DAT text as the
            // format string. Keep it as a formatting adapter instead of treating the
            // record text as a literal.
            virtual void prfExitMessageLine(const char *format, const char *direction) = 0;
    };

    struct VisibleExitDisplayContext
    {
            PlayerRecords &players;
            RoomRecords &rooms;
            MessageCache &messages;
            BufferedGameOutput &output;
            VisibleExitDisplayFormatting &formatting;
    };

    // 0043584d. A null room is resolved from the player's current location.
    void display_visible_exits(int user, RoomRecord *room, std::uint8_t sendOutput, VisibleExitDisplayContext &context);

} // namespace wccmmud
