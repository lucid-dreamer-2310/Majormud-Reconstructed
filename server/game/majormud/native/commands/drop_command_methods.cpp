#include "drop_command_methods.hpp"

#include <algorithm>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr std::string_view clearBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                    "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr std::string_view clearWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr std::string_view clearBrown = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                "\x1b[[\x1b[0;33m| \b \b \b \b]";

        std::uint32_t &playerCurrency(PlayerRecord &player, std::size_t index)
        {
            switch (index)
            {
            case 0:
                return player.copper;
            case 1:
                return player.silver;
            case 2:
                return player.gold;
            case 3:
                return player.platinum;
            default:
                return player.runic;
            }
        }

        std::uint32_t &roomCurrency(RoomRecord &room, std::size_t index)
        {
            switch (index)
            {
            case 0:
                return room.copperAt544;
            case 1:
                return room.silverAt540;
            case 2:
                return room.goldAt53C;
            case 3:
                return room.platinumAt538;
            default:
                return room.runicAt534;
            }
        }

        std::string amountAndCurrency(std::uint32_t amount, std::size_t currency, const CurrencyNames &names)
        {
            return std::to_string(amount) + " " +
                   std::string(proper_currency_name(static_cast<std::int32_t>(amount), currency, names));
        }

        void finishDrop(PlayerRecord &player, int user, DropCommandRuntime &runtime)
        {
            runtime.updateEncumbrance(player);
            runtime.calculateSecondaryStats(user, 2);
        }

    } // namespace

    // 00466522. DROP first attempts an inventory-name match; if none exists, a
    // three-token command is interpreted as an amount and currency instead.
    std::uint32_t cmd_drop(PlayerRecord *player, DropCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);

        if (runtime.argumentCount() == 1)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: DROP {Item Name}\r");
            runtime.tell_user(user);
            finishDrop(*player, user, runtime);
            return 1;
        }

        runtime.rstrin();
        std::int32_t uses = 0;
        std::int32_t matchedWords = 0;
        std::uint8_t slot = 0;
        std::int32_t matchCount = 0;
        auto *item = runtime.findItemInInventory(user, runtime.argument(1), uses, matchedWords, slot, matchCount, 4);
        if (matchCount > 1)
        {
            runtime.terminateMultipleMatches(false);
            return 1;
        }
        runtime.terminateMultipleMatches(true);

        if (item)
        {
            const auto itemNumber = item->number;
            if (item->nonDroppableAt428 != 0)
            {
                runtime.append(clearBrightRed);
                runtime.append("You may not drop that item!\r");
                runtime.tell_user(user);
                return 1;
            }

            const bool protectedWhileWorn =
                (item_has_ability(82, 0, item, runtime) || item_has_ability(83, 0, item, runtime)) &&
                user_is_wearing(user, itemNumber, runtime);
            if (protectedWhileWorn)
            {
                const auto copies = static_cast<std::size_t>(
                    std::count(std::begin(player->inventoryItems), std::end(player->inventoryItems), itemNumber));
                if (copies < 2)
                {
                    runtime.append(clearBrightRed);
                    runtime.append("You may not drop that item!\r");
                    runtime.tell_user(user);
                    return 1;
                }
            }

            if (static_cast<std::int32_t>(slot) == player->lightItemSlotAt6BA)
            {
                runtime.removeArmour(user, runtime.argument(1), false);
            }

            item = const_cast<ItemRecord *>(runtime.get_item_data(itemNumber));
            // TODO: fix (native behavior): cmd_drop dereferences this reloaded
            // record without checking whether the cache lookup failed.
            runtime.removeItemFromInventory(user, itemNumber, uses);
            const auto roomResult =
                runtime.addItemToRoom(player->roomNumber, player->mapNumber, itemNumber, false, uses);
            if (roomResult == -1)
            {
                runtime.addItemToInventory(user, 0, uses, item);
                runtime.append(brightRed);
                runtime.append("There is no room to drop " + std::string(item->name) + " here.\r");
                runtime.tell_user(user);
            }
            else
            {
                runtime.append(clearLine);
                runtime.append("You dropped " + std::string(item->name) + ".\r");
                runtime.tell_user(user);
                runtime.append(clearBrown);
                runtime.append(std::string(player->name) + " dropped " + item->name + ".\r");
                runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 20, 1, 1, 0xff);
            }
            finishDrop(*player, user, runtime);
            return 1;
        }

        if (runtime.argumentCount() < 3)
        {
            runtime.append(brightRed);
            runtime.append("You don't have " + std::string(runtime.argument(1)) + " to drop!\r");
            runtime.tell_user(user);
            finishDrop(*player, user, runtime);
            return 1;
        }

        const auto parsedAmount = runtime.parseNumber(runtime.argument(1));
        if (parsedAmount < 1)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: DROP {Amount} {Currency}\r");
            runtime.tell_user(user);
            finishDrop(*player, user, runtime);
            return 1;
        }

        const auto amount = static_cast<std::uint32_t>(parsedAmount);
        const auto matchedCurrency = runtime.matchCurrency(runtime.argument(2));
        if (matchedCurrency == -1)
        {
            runtime.append(clearBrightRed);
            runtime.append("Syntax: DROP " + std::to_string(amount) + " {Currency}\r");
            runtime.tell_user(user);
            finishDrop(*player, user, runtime);
            return 1;
        }

        const auto currency = static_cast<std::size_t>(matchedCurrency);
        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        // The matcher normally returns 0..4. Its out-of-range result takes the
        // original switch default: report the internal error, then the ordinary
        // insufficient-funds message without changing either record.
        if (matchedCurrency < 0 || matchedCurrency > 4)
        {
            runtime.internalError("drop currency", user);
            runtime.append(clearBrightRed);
            runtime.append("You don't have " + amountAndCurrency(amount, currency, runtime.currencyNames()) +
                           " to drop!\r");
            runtime.tell_user(user);
            finishDrop(*player, user, runtime);
            return 1;
        }

        // Native currency case arms dereference the returned room pointer without
        // checking a failed cache lookup.

        auto &held = playerCurrency(*player, currency);
        if (amount > held)
        {
            runtime.append(clearBrightRed);
            runtime.append("You don't have " + amountAndCurrency(amount, currency, runtime.currencyNames()) +
                           " to drop!\r");
            runtime.tell_user(user);
        }
        else
        {
            held -= amount;
            roomCurrency(*room, currency) += amount;
            room->dirty = 1;

            runtime.append(clearWhite);
            runtime.append("You dropped " + amountAndCurrency(amount, currency, runtime.currencyNames()) + ".\r");
            runtime.tell_user(user);
            runtime.append(clearBrown);
            runtime.append(std::string(player->name) + " dropped some " + runtime.currencyNames().plural[currency] +
                           ".\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 20, 1, 1, 0xff);
        }

        finishDrop(*player, user, runtime);
        return 1;
    }

} // namespace wccmmud
