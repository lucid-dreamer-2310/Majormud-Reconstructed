#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

namespace wccmmud
{

    // The host prf formatter consumes a caller-supplied printf-style template.
    // Keeping these two legacy argument shapes at the output boundary avoids
    // inventing substitutions for templates supplied by WCCMSG2/game data.
    class RoomSpellMessageOutput : public BufferedGameOutput
    {
        public:
            virtual void appendRoomSpellFormat(std::string_view pattern, std::string_view roomLabel,
                                               std::string_view spellName, std::int32_t value) = 0;
            virtual void appendValueFormat(std::string_view pattern, std::int32_t value) = 0;
            virtual void prfPrompt(int user) = 0;
    };

    // FUN_00474668. Sends one room-spell result to a player.
    void display_room_spell_result(const char *resultFormat, int user, const SpellRecord *spell, std::int32_t value,
                                   PlayerRecords &players, MessageCache &messages, RoomSpellMessageOutput &output);

} // namespace wccmmud
