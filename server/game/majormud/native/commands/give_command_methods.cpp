#include "give_command_methods.hpp"

#include "support_methods.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view clearAndBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                       "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";

        std::int32_t signed32(std::uint32_t value)
        {
            if (value <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
            {
                return static_cast<std::int32_t>(value);
            }
            return static_cast<std::int32_t>(static_cast<std::int64_t>(value) - 0x100000000LL);
        }

        std::uint32_t *currencyBalance(PlayerRecord &player, std::int32_t currency)
        {
            switch (currency)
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

        // The transfer lines name runic coins with DAT_00482cdc (plural[4]); the
        // shortfall line uses the currency table entry 00480258 (singular[4]).
        std::string_view giveCurrencyName(std::int32_t currency, const CurrencyNames &names)
        {
            constexpr std::array<std::string_view, 4> fixed{"copper", "silver", "gold", "platinum"};
            if (currency >= 0 && currency < static_cast<std::int32_t>(fixed.size()))
            {
                return fixed[static_cast<std::size_t>(currency)];
            }
            return names.plural[4];
        }

        void reportCurrencyTransfer(PlayerRecord &giver, PlayerRecord &recipient, int recipientUser,
                                    std::uint32_t amount, std::int32_t currency, GiveCommandRuntime &runtime)
        {
            const auto name = giveCurrencyName(currency, runtime.currencyNames());
            runtime.append(clearLine);
            runtime.append("You gave " + std::string(recipient.name) + " " + std::to_string(amount) + " " +
                           std::string(name) + "\r");
            runtime.tell_user(runtime.currentUser());

            runtime.append(clearLine);
            runtime.append(std::string(giver.name) + " gave you " + std::to_string(amount) + " " + std::string(name) +
                           "\r");
            runtime.prfPrompt(recipientUser);
            runtime.tell_user(recipientUser);

            runtime.append(clearLine);
            runtime.append(std::string(giver.name) + " just gave " + recipient.name + " some coins.\r");
            runtime.tell_room(giver.mapNumber, giver.roomNumber, runtime.currentUser(), recipientUser, 0, 1, 1, 0xff);
        }

        void giveCurrency(PlayerRecord &giver, PlayerRecord &recipient, int recipientUser, std::uint32_t &amount,
                          std::int32_t currency, std::uint32_t maximumWeight, GiveCommandRuntime &runtime)
        {
            auto *giverBalance = currencyBalance(giver, currency);
            auto *recipientBalance = currencyBalance(recipient, currency);
            if (!giverBalance || !recipientBalance)
            {
                runtime.internalError("give currency", runtime.currentUser());
                return;
            }

            if (*giverBalance < amount)
            {
                runtime.append(clearLine);
                if (currency == 4)
                {
                    runtime.append("You do not have that many " + runtime.currencyNames().singular[4] + "!\r");
                }
                else
                {
                    runtime.append("You do not have that much " +
                                   std::string(giveCurrencyName(currency, runtime.currencyNames())) + "!\r");
                }
                runtime.tell_user(runtime.currentUser());
                return;
            }

            *giverBalance -= amount;
            *recipientBalance += amount;
            std::int32_t returned = 0;
            while (maximumWeight < get_coin_weight(-1, &recipient, runtime) +
                                       static_cast<std::uint32_t>(recipient.carriedItemWeight) &&
                   *recipientBalance != 0 && returned < 500 && signed32(amount) > 0)
            {
                ++returned;
                --*recipientBalance;
                ++*giverBalance;
                --amount;
            }

            reportCurrencyTransfer(giver, recipient, recipientUser, amount, currency, runtime);
        }

        bool targetCanBeSeen(const PlayerRecord &giver, const PlayerRecord &recipient)
        {
            return recipient.movementBlockAt5F6 == 0 || (giver.flagsAt6F4 & 0x2000u) != 0;
        }

    } // namespace

    // 00467744. Commands shorter than four tokens are left unhandled. A positive
    // first token selects currency; all other input enters the item-name path.
    std::uint32_t cmd_give(PlayerRecord *player, MultipleOptions &options, GiveCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        if (runtime.argumentCount() < 4)
        {
            return 0;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;

        std::uint32_t amount = static_cast<std::uint32_t>(runtime.parseNumber(runtime.argument(1)));
        if (signed32(amount) < 1)
        {
            runtime.rstrin();
            std::int32_t uses = 0;
            int matchedWords = 0;
            std::uint8_t slot = 0;
            int matchCount = 0;
            auto *item = const_cast<ItemRecord *>(runtime.findItemInInventory(
                user, runtime.argument(1), uses, matchedWords, slot, matchCount, 4, options));
            if (matchCount > 1)
            {
                terminate_multiple_matches(0, options, runtime);
                return 1;
            }
            terminate_multiple_matches(1, options, runtime);
            if (!item)
            {
                return 0;
            }

            const std::uint32_t itemNumber = item->number;
            if (item->nonDroppableAt428 != 0)
            {
                runtime.append(clearAndBrightRed);
                runtime.append("You may not give that item away!\r");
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
                    runtime.append(clearAndBrightRed);
                    runtime.append("You may not give that item away!\r");
                    runtime.tell_user(user);
                    return 1;
                }
            }

            runtime.parsin();
            if (static_cast<std::uint32_t>(slot) == static_cast<std::int32_t>(player->lightItemSlotAt6BA))
            {
                runtime.removeArmour(user, runtime.argument(1), false);
            }
            if (runtime.sameto(runtime.argument(matchedWords + 1), "to") == 0)
            {
                return 0;
            }

            runtime.rstrin();
            std::uint32_t targetType = 0;
            std::uint32_t auxiliary = 0;
            matchCount = 0;
            const auto targetUser =
                runtime.findActionTarget(player->roomNumber, player->mapNumber, runtime.argument(matchedWords + 2),
                                         targetType, auxiliary, matchCount, 0x83, options);
            if ((targetType & 0x20u) != 0)
            {
                terminate_multiple_matches(0, options, runtime);
                return 1;
            }
            terminate_multiple_matches(1, options, runtime);
            if (targetType != 1)
            {
                return 0;
            }

            auto *recipient = runtime.get_player(static_cast<int>(targetUser));
            if (!recipient)
            {
                return 1;
            }
            if (!targetCanBeSeen(*player, *recipient))
            {
                return 0;
            }
            if ((recipient->flagsAt700 & 0x0008u) != 0)
            {
                runtime.append(clearLine);
                runtime.append(std::string(recipient->name) + " refuses your offer.\r");
                runtime.tell_user(user);
                return 1;
            }

            item = const_cast<ItemRecord *>(runtime.get_item_data(itemNumber));
            if (!item)
            {
                return 1;
            }
            runtime.removeItemFromInventory(user, itemNumber, uses);
            if (!runtime.addItemToInventory(static_cast<int>(targetUser), 0, uses, item))
            {
                // The insertion helper's buffered error is sent to the recipient.
                runtime.tell_user(static_cast<int>(targetUser));
                runtime.append(std::string(get_player_name(static_cast<int>(targetUser), runtime)) +
                               " cannot accept your offer.\r");
                runtime.tell_user(user);
                // TODO: fix (native behavior): rollback failure is ignored.
                runtime.addItemToInventory(user, 0, uses, item);
                return 1;
            }

            runtime.savePlayer(user);
            runtime.savePlayer(static_cast<int>(targetUser));
            runtime.append(clearLine);
            // TODO: fix (native behavior): the post-transfer reload is unchecked.
            item = const_cast<ItemRecord *>(runtime.get_item_data(itemNumber));
            runtime.append("You just gave " + std::string(item->name) + " to " +
                           get_player_name(static_cast<int>(targetUser), runtime) + ".\r");
            runtime.tell_user(user);

            runtime.append(clearLine);
            runtime.append(std::string(get_player_name(user, runtime)) + " just gave you " + item->name + ".\r");
            runtime.prfPrompt(static_cast<int>(targetUser));
            runtime.tell_user(static_cast<int>(targetUser));

            runtime.append(clearLine);
            // The DLL pushes the recipient's name first, so its lookup runs first.
            const std::string recipientName = get_player_name(static_cast<int>(targetUser), runtime);
            runtime.append(std::string(get_player_name(user, runtime)) + " just gave " + recipientName +
                           " something.\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, static_cast<int>(targetUser), 0, 1, 1, 0xff);
            return 1;
        }

        const auto currency = runtime.matchCurrency(runtime.argument(2));
        if (currency == -1 || runtime.sameto(runtime.argument(3), "to") == 0)
        {
            runtime.append(clearAndBrightRed);
            runtime.append("Syntax: GIVE {amount} {currency} TO {someone}\r");
            runtime.tell_user(user);
            return 1;
        }

        runtime.rstrin();
        std::uint32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        int matchCount = 0;
        const auto targetUser = runtime.findActionTarget(player->roomNumber, player->mapNumber, runtime.argument(4),
                                                         targetType, auxiliary, matchCount, 0x83, options);
        if ((targetType & 0x20u) != 0)
        {
            terminate_multiple_matches(0, options, runtime);
            return 1;
        }
        terminate_multiple_matches(1, options, runtime);
        if (targetType != 1)
        {
            runtime.append(clearAndBrightRed);
            runtime.append("Why would you want to give to that?\r");
            runtime.tell_user(user);
            return 1;
        }

        auto *recipient = runtime.get_player(static_cast<int>(targetUser));
        if (!recipient)
        {
            return 1;
        }
        if (!targetCanBeSeen(*player, *recipient))
        {
            runtime.append(clearAndBrightRed);
            runtime.append("Why would you want to give to that?\r");
            runtime.tell_user(user);
            return 1;
        }
        if ((recipient->flagsAt700 & 0x0008u) != 0)
        {
            runtime.append(clearAndBrightRed);
            runtime.append(std::string(recipient->name) + " refuses your offer.\r");
            runtime.tell_user(user);
            return 1;
        }

        const std::uint32_t maximumWeight = get_max_weight(-1, recipient, runtime, runtime);
        const std::uint32_t recipientWeight =
            get_coin_weight(-1, recipient, runtime) + static_cast<std::uint32_t>(recipient->carriedItemWeight);
        const std::uint32_t capacity = static_cast<std::uint32_t>((maximumWeight - recipientWeight) * 3u);
        if (signed32(capacity) < 0)
        {
            amount = 0;
        }
        else if (signed32(capacity) < signed32(amount))
        {
            amount = capacity;
        }

        giveCurrency(*player, *recipient, static_cast<int>(targetUser), amount, currency, maximumWeight, runtime);
        runtime.savePlayer(user);
        runtime.savePlayer(static_cast<int>(targetUser));
        return 1;
    }

} // namespace wccmmud
