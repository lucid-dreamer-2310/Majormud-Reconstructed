#pragma once

#include "wccmmud_api.h"
#include <cstddef>
#include <deque>
#include <string>

namespace wccmmud::host
{

// Transport-owned queues. Bytes already sent to the socket cannot be recalled.
// Telnet negotiation state is separate from the user's assembled input line.
struct TerminalBuffers
{
        std::string line;
        std::size_t lineCursor = 0;
        std::string pendingOutput;
        std::size_t pendingOffset = 0;
        bool previousWasCarriageReturn = false;
        enum class EscapeState : unsigned char
        {
            data,
            escape,
            cursor
        };
        EscapeState escapeState = EscapeState::data;
        std::string escapeParameters;
        std::deque<int> pendingStatuses;
};

inline bool applyTerminalControl(TerminalBuffers &terminal, unsigned operation, int value)
{
    switch (operation)
    {
    case WCCMMUD_TERMINAL_CLEAR_OUTPUT:
        terminal.pendingOutput.clear();
        terminal.pendingOffset = 0;
        return true;
    case WCCMMUD_TERMINAL_INJECT_STATUS:
        // Supplied WG BRKTHU.H: 3 is CRSTG (line available), not Ctrl-C.
        // The current standalone transport implements this status only.
        if (value != 3)
        {
            return false;
        }
        terminal.pendingStatuses.push_back(value);
        return true;
    case WCCMMUD_TERMINAL_CLEAR_INPUT:
        terminal.line.clear();
        terminal.lineCursor = 0;
        terminal.previousWasCarriageReturn = false;
        terminal.escapeState = TerminalBuffers::EscapeState::data;
        terminal.escapeParameters.clear();
        return true;
    default:
        return false;
    }
}

} // namespace wccmmud::host
