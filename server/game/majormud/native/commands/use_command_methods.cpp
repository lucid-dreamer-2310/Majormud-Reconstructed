#include "use_command_methods.hpp"

#include <cstdio>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";

        void clear_movement_state(PlayerRecord &player)
        {
            player.flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
            player.flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        }

        void send_error(UseCommandRuntime &runtime, const char *text)
        {
            runtime.append(text);
            runtime.tell_user(runtime.currentUser());
        }

    } // namespace

    // 00460d5c. Item matching reports how many command words formed the item name;
    // the first word after that span is the optional action target.
    std::uint32_t cmd_use(PlayerRecord *player, std::int32_t actionType, UseCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const auto user = runtime.currentUser();

        if (runtime.argumentCount() == 1)
        {
            // One prf("%sSyntax: ...", brightRed).
            runtime.append(std::string(brightRed) +
                           (actionType == 0x6e ? "Syntax: Read {Item}\r" : "Syntax: USE {Item to use} [{target}]\r"));
            runtime.tell_user(user);
            return 1;
        }

        runtime.rstrin();
        std::int32_t uses = 0;
        std::int32_t matchedWords = 0;
        std::uint8_t inventorySlot = 0;
        std::int32_t matches = 0;
        auto *matchedItem =
            runtime.findItemInInventory(user, runtime.argument(1), uses, matchedWords, inventorySlot, matches, 4);
        if (matches > 1)
        {
            runtime.terminateMultipleMatches(false);
            return 1;
        }
        runtime.terminateMultipleMatches(true);

        if (!matchedItem || uses == 0)
        {
            if (matchedItem && uses == 0)
            {
                runtime.append(brightRed);
                runtime.append(std::string("There are no more uses in ") + matchedItem->name + ".\r");
                runtime.tell_user(user);
                return 1;
            }
            if (actionType == 0x6e)
            {
                clear_movement_state(*player);
                return runtime.cmdLook(*player, actionType);
            }
            const auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
            if (room && room->specialCommandText != 0 && runtime.performSpecialCommand(user, room->specialCommandText))
            {
                runtime.prfPrompt(user);
                runtime.tell_user(user);
                return 1;
            }
            runtime.append(brightRed);
            runtime.append(std::string("You don't have ") + runtime.argument(1) + ".\r");
            runtime.tell_user(user);
            return 1;
        }

        const auto itemNumber = matchedItem->number;
        if (!runtime.userCanUse(*player, *matchedItem))
        {
            send_error(runtime, "You may not use that item!\r");
            return 1;
        }

        // Native dereferences the get_item_data result without a null check.
        auto *item = const_cast<ItemRecord *>(runtime.get_item_data(itemNumber));
        if (!item)
        {
            return 1;
        }
        if (item->equipRequirementAt398 == 0)
        {
            if (item->typeAt2F4 == 1 && item->number != player->weaponHand)
            {
                send_error(runtime, "You must have that item readied to use it!\r");
                return 1;
            }
        }
        else
        {
            bool worn = false;
            for (const auto wornItem : player->wornItems)
            {
                if (wornItem == item->number)
                {
                    worn = true;
                }
            }
            if (!worn)
            {
                send_error(runtime, "You must be wearing that item to use it!\r");
                return 1;
            }
        }

        runtime.parsin();
        bool used = false;
        if (runtime.argumentCount() == matchedWords + 1)
        {
            if (item->typeAt2F4 == 6)
            {
                clear_movement_state(*player);
                return runtime.cmdLight(*player, actionType);
            }
            used = runtime.useNoTarget(*item, user, actionType);
        }
        else
        {
            runtime.rstrin();
            const auto *targetText = runtime.argument(matchedWords + 1);
            if (item->typeAt2F4 == 7)
            {
                player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
                std::int32_t command = 0;
                used = runtime.parseCommand(command, targetText) != 0 && command < 10 &&
                       runtime.useNoTarget(*item, user, command);
            }
            else
            {
                std::uint32_t targetType = 0;
                std::uint32_t auxiliary = 0;
                std::int32_t ordinal = 0;
                const auto target = runtime.findActionTarget(player->roomNumber, player->mapNumber, targetText,
                                                             targetType, auxiliary, ordinal, 0xf037);
                if ((targetType & 0x20u) != 0)
                {
                    runtime.terminateMultipleMatches(false);
                    return 1;
                }
                runtime.terminateMultipleMatches(true);
                if (runtime.diagnosticsEnabled(user))
                {
                    char diagnostic[96]{};
                    std::snprintf(diagnostic, sizeof diagnostic, "Target type: %d, target: %d\r",
                                  static_cast<int>(targetType), static_cast<int>(runtime.callerSavedEdi()));
                    runtime.append(diagnostic);
                    runtime.tell_user(user);
                }

                switch (targetType)
                {
                case 1:
                    used = runtime.usePlayerTarget(*item, user, static_cast<int>(target), actionType);
                    break;
                case 2:
                    used = runtime.useMonsterTarget(*item, user, target, actionType);
                    break;
                case 4:
                case 8:
                    used = runtime.useItemTarget(*item, user, target);
                    break;
                case 0x10:
                    used = runtime.useSpellTarget(*item, user, target);
                    break;
                default:
                    if (item->typeAt2F4 == 6)
                    {
                        clear_movement_state(*player);
                        return runtime.cmdLight(*player, actionType);
                    }
                    if (item->typeAt2F4 == 7)
                    {
                        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
                        std::int32_t command = 0;
                        used = runtime.parseCommand(command, targetText) != 0 && command < 10 &&
                               runtime.useNoTarget(*item, user, command);
                    }
                    else
                    {
                        used = runtime.useNoTarget(*item, user, actionType);
                    }
                    break;
                }
            }
        }

        item = const_cast<ItemRecord *>(runtime.get_item_data(itemNumber));
        if (used)
        {
            clear_movement_state(*player);
            runtime.deductItemCharge(user, item, uses);
        }
        return 1;
    }

} // namespace wccmmud
