#include "room_spell_message.hpp"

#include <array>
#include <string>

namespace wccmmud
{

    // 00474668. The DLL builds a temporary format string by appending CR to the
    // caller's template, then passes either three arguments or just the value to
    // prf according to spell flag bit zero. The template's expansion is a host
    // output operation; the control flow and argument selection are local here.
    void display_room_spell_result(const char *resultFormat, int user, const SpellRecord *spell, std::int32_t value,
                                   PlayerRecords &players, MessageCache &messages, RoomSpellMessageOutput &output)
    {
        const auto *player = players.get_player(user);
        if (!spell || !player)
        {
            return;
        }

        const MessageRecord *message = nullptr;
        for (std::size_t slot = 0; slot < 10; ++slot)
        {
            if (spell->abilityIds[slot] != 0x73)
            {
                continue;
            }
            const auto number = static_cast<std::uint32_t>(static_cast<std::int32_t>(spell->abilityValues[slot]));
            if (number != 0)
            {
                message = messages.get_message_data(number);
            }
            break;
        }

        static constexpr std::array<std::string_view, 4> roomColour = {
            "\x1b[[\x1b[1;34m| \b \b \b \b]",
            "\x1b[[\x1b[1;34m| \b \b \b \b]",
            "\x1b[[\x1b[1;36m| \b \b \b \b]",
            "\x1b[[\x1b[1;36m| \b \b \b \b]",
        };
        constexpr std::string_view red = "\x1b[[\x1b[1;31m| \b \b \b \b]";
        output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
        const auto style = static_cast<std::size_t>(player->colourModeAt7D0);
        output.append(spell->typeAtC4 == 3 ? roomColour.at(style) : red);

        if (resultFormat && *resultFormat)
        {
            const std::string pattern = std::string(resultFormat) + '\r';
            if ((spell->flagsAtA4 & 1u) != 0)
            {
                output.appendValueFormat(pattern, value);
            }
            else
            {
                output.appendRoomSpellFormat(pattern, "The room", spell->name, value);
            }
        }
        if (message && message->line3[0] != '\0')
        {
            // One prf("%s\r", line3) in the DLL.
            output.append(std::string(message->line3) + '\r');
        }
        output.prfPrompt(user);
        output.tell_user(user);
    }

} // namespace wccmmud
