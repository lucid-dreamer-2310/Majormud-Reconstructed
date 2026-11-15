#include "hide_command_methods.hpp"

#include <algorithm>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto clearRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                  "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto normalWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";

        std::uint32_t *playerCurrency(PlayerRecord &player, int index)
        {
            switch (index)
            {
            case 0:
                return &player.copper;
            case 1:
                return &player.silver;
            case 2:
                return &player.gold;
            case 3:
                return &player.platinum;
            case 4:
                return &player.runic;
            default:
                return nullptr;
            }
        }

        std::uint32_t *roomCurrency(RoomRecord &room, int index)
        {
            switch (index)
            {
            case 0:
                return &room.hiddenCopperAt558;
            case 1:
                return &room.hiddenSilverAt554;
            case 2:
                return &room.hiddenGoldAt550;
            case 3:
                return &room.hiddenPlatinumAt54C;
            case 4:
                return &room.hiddenRunicAt548;
            default:
                return nullptr;
            }
        }

        std::string currencyText(std::uint32_t amount, int index, const CurrencyNames &names)
        {
            return std::to_string(amount) + " " +
                   std::string(
                       proper_currency_name(static_cast<std::int32_t>(amount), static_cast<std::size_t>(index), names));
        }

    } // namespace

    // 00466b1f. No-argument HIDE attempts personal concealment; an argument first
    // names an inventory item, then falls back to amount and currency syntax.
    std::uint32_t cmd_hide(PlayerRecord *player, AutocombatState &combat, HideCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        player->flagsAt6F4 &= 0xfbffu;
        player->flagsAt7C8 &= 0xfeffu;
        const auto finish = [&](std::uint32_t result)
        {
            runtime.calculateSecondaryStats(user, 2);
            return result;
        };

        if (runtime.argumentCount() == 1)
        {
            player->movementBlockAt5F6 = 0;
            if (is_inside_autocombat(user, combat) || is_being_attacked(user, combat, runtime) ||
                player->sneakBlockAt6F0 > 0 || runtime.monsterCouldAttack(-1, player))
            {
                runtime.append("Attempting to hide...");
                runtime.tell_user(user);
                runtime.append(" You don't think you are hidden.\r");
                runtime.tell_user(user);
                runtime.addDelay(user, 1);
                return finish(2);
            }
            if ((player->flagsAt7C8 & 0x0020u) != 0)
            {
                runtime.append("You can't seem to move anywhere to hide!\r");
                runtime.tell_user(user);
                return finish(2);
            }
            if ((player->flagsAt7C8 & 0x0200u) != 0)
            {
                runtime.append("You are too stunned to move anywhere to hide!\r");
                runtime.tell_user(user);
                return finish(2);
            }
            if (!delay_done(user, runtime))
            {
                runtime.append(clearLine);
                runtime.append("You must wait before you may do that!\r");
                runtime.tell_user(user);
                return finish(2);
            }
            runtime.append(clearLine);
            runtime.addDelay(user, 1);
            runtime.append("Attempting to hide...");
            runtime.tell_user(user);
            const auto chance = calculate_stealth_chance(*player, 95, user, runtime, runtime, runtime);
            if (runtime.genrdn(0, 100) < chance)
            {
                player->movementBlockAt5F6 = 1;
                runtime.append("\r");
            }
            else if (runtime.genrdn(0, 100) < static_cast<std::int16_t>(player->perception))
            {
                runtime.append(" You don't think you are hidden.\r");
            }
            else
            {
                runtime.append("\r");
            }
            runtime.tell_user(user);
            return finish(2);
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
        if (!item)
        {
            if (runtime.argumentCount() < 3)
            {
                return finish(0);
            }
            const auto parsedAmount = runtime.parseNumber(runtime.argument(1));
            if (parsedAmount < 1)
            {
                return finish(0);
            }
            const auto amount = static_cast<std::uint32_t>(parsedAmount);
            const int currency = runtime.matchCurrency(runtime.argument(2));
            if (currency == -1)
            {
                runtime.append(brightRed);
                runtime.append("Syntax: HIDE " + std::to_string(amount) + " {Currency}\r");
                runtime.tell_user(user);
                return finish(1);
            }
            auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
            if (currency < 0 || currency > 4)
            {
                runtime.internalError("hide currency", user);
                runtime.append(brightRed);
                runtime.append("You don't have " + currencyText(amount, currency, runtime.currencyNames()) +
                               " to hide!\r");
                runtime.tell_user(user);
                return finish(1);
            }
            // The original dereferences the room pointer only after the held-coin
            // check. A missing room therefore still permits the refusal response.
            auto *held = playerCurrency(*player, currency);
            const auto label = currencyText(amount, currency, runtime.currencyNames());
            if (amount > *held)
            {
                runtime.append(brightRed);
                runtime.append("You don't have " + label + " to hide!\r");
            }
            else
            {
                *held -= amount;
                auto *hidden = roomCurrency(*room, currency);
                *hidden += amount;
                room->dirty = 1;
                runtime.append(normalWhite);
                runtime.append("You hid " + label + ".\r");
            }
            runtime.tell_user(user);
            return finish(1);
        }

        const auto itemNumber = item->number;
        if (item->nonDroppableAt428 != 0)
        {
            runtime.append(clearRed);
            runtime.append("You may not hide that item!\r");
            runtime.tell_user(user);
            return 1;
        }
        const bool protectedWhileWorn =
            (item_has_ability(82, 0, item, runtime) || item_has_ability(83, 0, item, runtime)) &&
            user_is_wearing(user, itemNumber, runtime);
        if (protectedWhileWorn)
        {
            const auto copies =
                std::count(std::begin(player->inventoryItems), std::end(player->inventoryItems), itemNumber);
            if (copies < 2)
            {
                runtime.append(clearRed);
                runtime.append("You may not hide that item!\r");
                runtime.tell_user(user);
                return 1;
            }
        }
        std::int32_t light = 0;
        std::string_view lightDescription;
        if (!can_see(user, player, &light, &lightDescription, runtime, runtime, runtime, runtime, runtime))
        {
            return 1;
        }
        if (static_cast<std::int32_t>(slot) == player->lightItemSlotAt6BA)
        {
            runtime.removeArmour(user, runtime.argument(1), false);
        }
        item = const_cast<ItemRecord *>(runtime.get_item_data(itemNumber));
        runtime.removeItemFromInventory(user, itemNumber, uses);
        const int placed = runtime.addItemToRoom(player->roomNumber, player->mapNumber, itemNumber, true, uses);
        if (placed == -1)
        {
            runtime.addItemToInventory(user, 0, uses, item);
            runtime.append(brightRed);
            runtime.append("There is no room to hide " + std::string(item->name) + " here.\r");
        }
        else
        {
            runtime.append("You hid " + std::string(item->name) + ".\r");
        }
        runtime.tell_user(user);
        return finish(1);
    }

} // namespace wccmmud
