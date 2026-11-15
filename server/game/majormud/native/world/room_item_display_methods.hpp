#pragma once

#include "command_methods.hpp"
#include "description_methods.hpp"
#include "game_methods.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace wccmmud
{

    // Native scratch at DAT_004790d8: 17 DWORD item ids and 17 WORD counts at
    // +0x190. The host keeps one shared instance, matching the DLL global.
    struct RoomItemDisplayScratch
    {
            std::array<std::uint32_t, 17> itemIds{};
            std::array<std::uint16_t, 17> itemCounts{};
    };

    class RoomItemDisplayFormatting
    {
        public:
            virtual ~RoomItemDisplayFormatting() = default;
            // Matches spr("%lu", amount). The result is shared scratch and must stay
            // valid until the immediately following prfCurrencyLine call.
            virtual std::string_view sprUnsignedLong(std::uint32_t amount) = 0;
            // Matches prf("%s %s", sprResult, currencyName) in the same output buffer.
            virtual void prfCurrencyLine(std::string_view sprResult, std::string_view currencyName) = 0;
    };

    struct RoomItemDisplayContext
    {
            PlayerRecords &players;
            ItemRecords &items;
            RoomRecords &rooms;
            GameSessions &sessions;
            RandomSource &random;
            const CurrencyNames &currencyNames;
            // DAT_00482cdc is one configured name pointer used for every runic amount.
            std::string_view runicCurrencyName;
            RoomItemDisplayScratch &scratch;
            RoomItemDisplayFormatting &formatting;
            BufferedGameOutput &output;
            ItemDescriptionRuntime &terminal;
    };

    // 004363a9. A null room is resolved from the player's current location.
    void display_items_in_room(int user, RoomRecord *room, std::uint8_t sendOutput, std::uint8_t hiddenSearch,
                               RoomItemDisplayContext &context);

} // namespace wccmmud
