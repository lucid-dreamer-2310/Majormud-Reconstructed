#pragma once

#include "game_methods.hpp"

#include <cstdio>
#include <stdexcept>
#include <vector>

namespace wccmmud::runtime
{

    // Imported output calls inside 00449f4d: line1 receives the spell name,
    // followed by CR, the target prompt and tell_user. Line2 is not broadcast.
    // The native caller owns the unconditional clear/yellow prefix.
    template <class Output>
    void emitSpellTermination(int user, const SpellRecord &spell, std::uint32_t number, MessageCache &messages,
                              Output &output)
    {
        const auto *message = messages.get_message_data(number);
        if (!message || message->line1[0] == '\0')
        {
            return;
        }
        const int length = std::snprintf(nullptr, 0, message->line1, spell.name);
        if (length < 0)
        {
            throw std::runtime_error("Spell termination format failed");
        }
        std::vector<char> bytes(static_cast<std::size_t>(length) + 1);
        std::snprintf(bytes.data(), bytes.size(), message->line1, spell.name);
        output.append({bytes.data(), static_cast<std::size_t>(length)});
        output.append("\r");
        output.prfPrompt(user);
        output.tell_user(user);
    }

} // namespace wccmmud::runtime
