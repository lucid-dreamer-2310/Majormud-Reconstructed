#include "room_item_display_methods.hpp"

#include "utility_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view kNoticeColour = "\x1b[[\x1b[0;36m| \b \b \b \b]";
        constexpr std::string_view kComma = ", ";
        constexpr std::string_view kHere = " here.\r";
        constexpr std::string_view kNothingRevealed = "Your search revealed nothing.\r";

        std::int16_t signedWord(std::uint16_t bits)
        {
            if (bits < 0x8000u)
            {
                return static_cast<std::int16_t>(bits);
            }
            return static_cast<std::int16_t>(static_cast<std::int32_t>(bits) - 0x10000);
        }

        std::int32_t signedDword(std::uint32_t bits)
        {
            if (bits <= 0x7fffffffu)
            {
                return static_cast<std::int32_t>(bits);
            }
            return static_cast<std::int32_t>(static_cast<std::int64_t>(bits) - 0x100000000ll);
        }

        void addCount(std::uint16_t &count, std::int16_t duplicates)
        {
            count = static_cast<std::uint16_t>(count + 1u);
            count = static_cast<std::uint16_t>(count + static_cast<std::uint16_t>(duplicates));
        }

        void addFirstCount(std::uint16_t &count, std::int16_t duplicates)
        {
            count = 1;
            count = static_cast<std::uint16_t>(count + static_cast<std::uint16_t>(duplicates));
        }

        void appendCurrency(std::uint32_t amount, std::string_view name, RoomItemDisplayFormatting &formatting)
        {
            const auto amountText = formatting.sprUnsignedLong(amount);
            formatting.prfCurrencyLine(amountText, name);
        }

        void markSearchedSlot(RoomRecord &room, int slot)
        {
            // Preserve the DLL's 15-case switch instead of deriving a bit for other
            // slots. The hidden-item loop currently reaches only cases 0 through 14.
            switch (slot)
            {
            case 0:
                room.searchStateAt568 |= 0x0001u;
                break;
            case 1:
                room.searchStateAt568 |= 0x0002u;
                break;
            case 2:
                room.searchStateAt568 |= 0x0004u;
                break;
            case 3:
                room.searchStateAt568 |= 0x0008u;
                break;
            case 4:
                room.searchStateAt568 |= 0x0010u;
                break;
            case 5:
                room.searchStateAt568 |= 0x0020u;
                break;
            case 6:
                room.searchStateAt568 |= 0x0040u;
                break;
            case 7:
                room.searchStateAt568 |= 0x0080u;
                break;
            case 8:
                room.searchStateAt568 |= 0x0100u;
                break;
            case 9:
                room.searchStateAt568 |= 0x0200u;
                break;
            case 10:
                room.searchStateAt568 |= 0x0400u;
                break;
            case 11:
                room.searchStateAt568 |= 0x0800u;
                break;
            case 12:
                room.searchStateAt568 |= 0x1000u;
                break;
            case 13:
                room.searchStateAt568 |= 0x2000u;
                break;
            case 14:
                room.searchStateAt568 |= 0x4000u;
                break;
            }
        }

    } // namespace

    void display_items_in_room(int user, RoomRecord *room, std::uint8_t sendOutput, std::uint8_t hiddenSearch,
                               RoomItemDisplayContext &context)
    {
        auto &scratch = context.scratch;
        for (std::size_t slot = 0; slot < 17; ++slot)
        {
            scratch.itemIds[slot] = 0;
            scratch.itemCounts[slot] = 0;
        }

        auto *player = context.players.get_player(user);
        if (!player)
        {
            return;
        }
        if (!room)
        {
            room = context.rooms.get_room_data(player->roomNumber, player->mapNumber);
        }
        if (!room)
        {
            return;
        }

        context.output.append(kNoticeColour);
        context.terminal.setTerminalTextSwitch(user, 0x4f);
        context.output.append("You notice ");

        std::uint8_t currencyCount;
        int itemSlotCount = 0;
        if (hiddenSearch == 0)
        {
            currencyCount = room->runicAt534 != 0;
            if (currencyCount != 0)
            {
                appendCurrency(room->runicAt534, context.runicCurrencyName, context.formatting);
            }

            if (room->platinumAt538 != 0)
            {
                if (currencyCount != 0)
                {
                    context.output.append(kComma);
                }
                const auto name = proper_currency_name(signedDword(room->platinumAt538), 3, context.currencyNames);
                appendCurrency(room->platinumAt538, name, context.formatting);
                currencyCount = static_cast<std::uint8_t>(currencyCount + 1u);
            }
            if (room->goldAt53C != 0)
            {
                if (currencyCount != 0)
                {
                    context.output.append(kComma);
                }
                const auto name = proper_currency_name(signedDword(room->goldAt53C), 2, context.currencyNames);
                appendCurrency(room->goldAt53C, name, context.formatting);
                currencyCount = static_cast<std::uint8_t>(currencyCount + 1u);
            }
            if (room->silverAt540 != 0)
            {
                if (currencyCount != 0)
                {
                    context.output.append(kComma);
                }
                const auto name = proper_currency_name(signedDword(room->silverAt540), 1, context.currencyNames);
                appendCurrency(room->silverAt540, name, context.formatting);
                currencyCount = static_cast<std::uint8_t>(currencyCount + 1u);
            }
            if (room->copperAt544 != 0)
            {
                if (currencyCount != 0)
                {
                    context.output.append(kComma);
                }
                const auto name = proper_currency_name(signedDword(room->copperAt544), 0, context.currencyNames);
                appendCurrency(room->copperAt544, name, context.formatting);
                currencyCount = static_cast<std::uint8_t>(currencyCount + 1u);
            }

            for (int slot = 0; slot < 17; ++slot)
            {
                const auto itemId = room->visibleItemIdsAt470[slot];
                if (itemId == 0)
                {
                    continue;
                }

                const auto *item = context.items.get_item_data(itemId);
                if (!item)
                {
                    room->dirty = 1;
                    room->visibleItemIdsAt470[slot] = 0;
                    room->visibleItemDuplicatesAt574[slot] = 0;
                    continue;
                }

                bool matched = false;
                int firstEmpty = 0;
                for (int grouped = 0; grouped < 17; ++grouped)
                {
                    if (item->number == scratch.itemIds[grouped])
                    {
                        addCount(scratch.itemCounts[grouped], room->visibleItemDuplicatesAt574[slot]);
                        matched = true;
                    }
                    else if (scratch.itemIds[grouped] == 0)
                    {
                        firstEmpty = grouped;
                    }
                }
                ++itemSlotCount;
                if (!matched)
                {
                    scratch.itemIds[firstEmpty] = item->number;
                    addFirstCount(scratch.itemCounts[firstEmpty], room->visibleItemDuplicatesAt574[slot]);
                }
            }

            if (currencyCount != 0 && itemSlotCount != 0)
            {
                context.output.append(kComma);
            }

            itemSlotCount = 0;
            for (int grouped = 0; grouped < 17; ++grouped)
            {
                if (scratch.itemIds[grouped] == 0)
                {
                    continue;
                }

                const auto *item = context.items.get_item_data(scratch.itemIds[grouped]);
                if (itemSlotCount > 0)
                {
                    context.output.append(kComma);
                }
                itemSlotCount += signedWord(scratch.itemCounts[grouped]);
                const auto quantity = signedWord(scratch.itemCounts[grouped]);
                if (quantity > 1)
                {
                    context.output.append(std::to_string(quantity));
                    context.output.append(" ");
                }
                if (item)
                {
                    context.output.append(item->name);
                }
            }
        }
        else
        {
            currencyCount = room->hiddenRunicAt548 != 0;
            if (currencyCount != 0)
            {
                appendCurrency(room->hiddenRunicAt548, context.runicCurrencyName, context.formatting);
            }

            if (room->hiddenPlatinumAt54C != 0)
            {
                if (currencyCount != 0)
                {
                    context.output.append(kComma);
                }
                const auto name =
                    proper_currency_name(signedDword(room->hiddenPlatinumAt54C), 3, context.currencyNames);
                appendCurrency(room->hiddenPlatinumAt54C, name, context.formatting);
                currencyCount = static_cast<std::uint8_t>(currencyCount + 1u);
            }
            if (room->hiddenGoldAt550 != 0)
            {
                if (currencyCount != 0)
                {
                    context.output.append(kComma);
                }
                const auto name = proper_currency_name(signedDword(room->hiddenGoldAt550), 2, context.currencyNames);
                appendCurrency(room->hiddenGoldAt550, name, context.formatting);
                currencyCount = static_cast<std::uint8_t>(currencyCount + 1u);
            }
            if (room->hiddenSilverAt554 != 0)
            {
                if (currencyCount != 0)
                {
                    context.output.append(kComma);
                }
                const auto name = proper_currency_name(signedDword(room->hiddenSilverAt554), 1, context.currencyNames);
                appendCurrency(room->hiddenSilverAt554, name, context.formatting);
                currencyCount = static_cast<std::uint8_t>(currencyCount + 1u);
            }
            if (room->hiddenCopperAt558 != 0)
            {
                if (currencyCount != 0)
                {
                    context.output.append(kComma);
                }
                const auto name = proper_currency_name(signedDword(room->hiddenCopperAt558), 0, context.currencyNames);
                appendCurrency(room->hiddenCopperAt558, name, context.formatting);
                currencyCount = static_cast<std::uint8_t>(currencyCount + 1u);
            }

            for (int slot = 0; slot < 15; ++slot)
            {
                const auto itemId = room->hiddenItemIdsAt4D8[slot];
                if (itemId == 0)
                {
                    continue;
                }

                const auto *item = context.items.get_item_data(itemId);
                if (!item)
                {
                    room->dirty = 1;
                    room->hiddenItemIdsAt4D8[slot] = 0;
                    room->hiddenItemDuplicatesAt596[slot] = 0;
                    continue;
                }

                if (item->visibilityAt39E == 0)
                {
                    continue;
                }
                const auto roll = context.random.genrdn(1, 100);
                const auto threshold = static_cast<std::int32_t>(signedWord(player->perception)) - 10;
                if (roll >= threshold)
                {
                    continue;
                }

                bool matched = false;
                int firstEmpty = 0;
                room->dirty = 1;
                markSearchedSlot(*room, slot);
                player->flagsAt6F4 |= 0x0010u;
                room->searcherCount = static_cast<std::uint8_t>(room->searcherCount + 1u);

                for (int grouped = 0; grouped < 15; ++grouped)
                {
                    if (item->number == scratch.itemIds[grouped])
                    {
                        addCount(scratch.itemCounts[grouped], room->hiddenItemDuplicatesAt596[slot]);
                        matched = true;
                    }
                    else if (scratch.itemIds[grouped] == 0)
                    {
                        firstEmpty = grouped;
                    }
                }
                ++itemSlotCount;
                if (!matched)
                {
                    scratch.itemIds[firstEmpty] = item->number;
                    addFirstCount(scratch.itemCounts[firstEmpty], room->hiddenItemDuplicatesAt596[slot]);
                }
            }

            if (currencyCount != 0 && itemSlotCount != 0)
            {
                context.output.append(kComma);
            }

            itemSlotCount = 0;
            for (int grouped = 0; grouped < 15; ++grouped)
            {
                if (scratch.itemIds[grouped] == 0)
                {
                    continue;
                }

                const auto *item = context.items.get_item_data(scratch.itemIds[grouped]);
                if (itemSlotCount > 0)
                {
                    context.output.append(kComma);
                }
                ++itemSlotCount;
                const auto quantity = signedWord(scratch.itemCounts[grouped]);
                if (quantity > 1)
                {
                    context.output.append(std::to_string(quantity));
                    context.output.append(" ");
                }
                if (item)
                {
                    context.output.append(item->name);
                }
            }
        }

        itemSlotCount += static_cast<int>(currencyCount);
        if (itemSlotCount < 1)
        {
            if (itemSlotCount == 0 && hiddenSearch != 0)
            {
                context.output.clrprf();
                const auto found = display_users_hidden_in_room(user, player, context.players, context.sessions,
                                                                context.random, context.output);
                if (found == 0)
                {
                    context.output.append(kNoticeColour);
                    context.output.append(kNothingRevealed);
                }
            }
            else if (itemSlotCount == 0)
            {
                context.output.clrprf();
            }
        }
        else
        {
            context.output.append(kHere);
            if (hiddenSearch != 0)
            {
                display_users_hidden_in_room(user, player, context.players, context.sessions, context.random,
                                             context.output);
            }
        }

        if (sendOutput != 0)
        {
            context.output.tell_user(user);
        }
        context.terminal.setTerminalTextSwitch(user, 0);
    }

} // namespace wccmmud
