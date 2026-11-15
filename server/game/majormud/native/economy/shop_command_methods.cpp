#include "shop_command_methods.hpp"

#include "economy_methods.hpp"
#include "item_trail_methods.hpp"
#include "related_methods.hpp"

#include <cstdlib>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto clearAndBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                           "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto clearAndBlue = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                      "\x1b[[\x1b[1;34m| \b \b \b \b]";
        constexpr auto clearAndRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                     "\x1b[[\x1b[1;31m| \b \b \b \b]";
        constexpr auto normalWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";

        Currency oneDenomination(std::uint32_t amount, std::uint32_t denomination)
        {
            Currency value{};
            switch (denomination)
            {
            case 0:
                value.copper = amount;
                break;
            case 1:
                value.silver = amount;
                break;
            case 2:
                value.gold = amount;
                break;
            case 3:
                value.platinum = amount;
                break;
            case 4:
                value.runic = amount;
                break;
            default:
                break;
            }
            return value;
        }

        std::uint32_t calculatePurchasePrice(std::uint32_t basePrice, const PlayerRecord &player,
                                             const ShopRecord &shop)
        {
            bool scaled = false;
            if (basePrice > 100000u)
            {
                basePrice /= 100u;
                scaled = true;
            }

            const auto charmFactor =
                static_cast<std::uint32_t>(110u - static_cast<std::uint32_t>(player.effectiveCharm) / 5u);
            // 0041c15d: the one-operand IMUL's high half is discarded (EDX is zeroed before the DIV), so the product
            // wraps.
            auto markedUp =
                static_cast<std::uint32_t>((static_cast<std::uint32_t>(shop.markupPercentAtD2) + 100u) * basePrice);
            markedUp /= 100u;
            auto price = static_cast<std::uint32_t>(charmFactor * markedUp);
            price /= 100u;
            if (scaled)
            {
                price = static_cast<std::uint32_t>(price * 100u);
            }
            return price;
        }

        void removePoisonSpells(int user, PlayerRecord &player, BuyItemRuntime &runtime)
        {
            player.spellStateAtBE = 0;
            for (std::size_t slot = 0; slot < 10; ++slot)
            {
                const auto spellNumber = player.activeSpells[slot];
                if (spellNumber == 0)
                {
                    continue;
                }
                const auto *spell = runtime.get_spell_data(spellNumber);
                if (!spell)
                {
                    player.activeSpells[slot] = 0;
                    player.activeSpellValues[slot] = 0;
                    player.activeSpellRounds[slot] = 0;
                    continue;
                }
                if (!runtime.spellHasAbility(0x13, *spell))
                {
                    continue;
                }
                const auto value = player.activeSpellValues[slot];
                player.activeSpells[slot] = 0;
                player.activeSpellValues[slot] = 0;
                player.activeSpellRounds[slot] = 0;
                runtime.terminateSpell(user, player, *spell, value);
            }
        }

    } // namespace

    // 0043bb08. A null result with a positive match count means the name helper
    // already displayed an ambiguous-match list, so LOOK treats the query as
    // handled. A unique catalog match is handled only while it is in stock.
    bool display_item_in_shop(int user, const char *query, PlayerRecords &players, RoomRecords &rooms,
                              ShopRecords &shops, ShopItemDisplayRuntime &runtime)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return false;
        }
        const auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->roomType != 1)
        {
            return false;
        }
        auto *shop = shops.get_shop_data(room->shopIdAt440);
        if (!shop)
        {
            return false;
        }

        std::int32_t matchCount = 0;
        const auto *item = runtime.getShopItemFromName(query, *shop, matchCount);
        if (!item)
        {
            return matchCount > 0;
        }
        if (!item_is_in_stock(*item, shop))
        {
            return false;
        }
        runtime.displayItemDescription(*item);
        return true;
    }

    // 0041b86f. Purchase an item or invoke a shop service. Duplicate catalog
    // entries, limited-owner updates and stock failures retain native ordering.
    void buy_item(std::uint32_t shopNumber, const char *query, MultipleOptions &options, GangCache &gangs,
                  BankbookCache *bankbooks, const CurrencyNames &currencyNames, const BuyItemSettings &settings,
                  BuyItemRuntime &runtime, CurrencyRates rates)
    {
        auto *shop = runtime.get_shop_data(shopNumber);
        auto *player = runtime.get_player(runtime.currentUser());
        if (!player || !shop || !query)
        {
            return;
        }
        if (!runtime.get_class_data(player->classId))
        {
            return;
        }

        const int user = runtime.currentUser();
        if (shop->typeAtCC == 5 && runtime.sameto(query, "healing") != 0)
        {
            const auto missing = static_cast<std::int32_t>(static_cast<std::int16_t>(player->maximumHitPoints)) -
                                 static_cast<std::int32_t>(player->healthAtB0);
            const auto price = static_cast<std::uint32_t>(missing * 2);
            const auto payment = oneDenomination(price, 0);
            if (runtime.checkCurrency(user, payment, rates))
            {
                runtime.append(clearAndBlue);
                runtime.append("You hand over");
                (void)runtime.deductCurrency(user, payment, true, currencyNames, rates);
                runtime.append(" and all your wounds are healed.\r");
                runtime.tell_user(user);
                player->healthAtB0 = static_cast<std::int16_t>(player->maximumHitPoints);
            }
            else
            {
                runtime.append(clearAndRed);
                runtime.append("You do not have sufficient funds to buy full healing!\r");
                runtime.tell_user(user);
            }
            return;
        }

        if (shop->typeAtCC == 5 && (runtime.sameto(query, "curing") != 0 || runtime.sameto(query, "cure poison") != 0))
        {
            const bool poisoned = player->spellStateAtBE != 0;
            const auto payment = oneDenomination(poisoned ? 25u : 15u, 1);
            if (!runtime.checkCurrency(user, payment, rates))
            {
                runtime.append(clearAndRed);
                runtime.append("You do not have sufficient funds to buy curing!\r");
                runtime.tell_user(user);
                return;
            }

            runtime.append(clearAndBlue);
            runtime.append("You hand over");
            (void)runtime.deductCurrency(user, payment, true, currencyNames, rates);
            runtime.append(poisoned ? " and your poisoning is cured.\r" : " and find that you were not poisoned!\r");
            runtime.tell_user(user);
            if (poisoned)
            {
                removePoisonSpells(user, *player, runtime);
            }
            return;
        }

        if (shop->typeAtCC == 8 && runtime.sameto(query, "training") != 0)
        {
            runtime.trainLevel(user);
            return;
        }

        std::uint32_t price = 0;
        bool available = false;
        bool buySpell = false; // Native initializes this flag but never sets it.
        std::uint8_t status = 0;
        std::uint16_t listedPrice = 0;
        std::size_t selectedSlot = 0;
        int matchCount = 0;
        auto *item = const_cast<ItemRecord *>(runtime.shopItemFromName(query, shop, &matchCount, options));
        if (!item)
        {
            if (matchCount > 0)
            {
                return;
            }
        }
        else
        {
            status = 1;
            if (shop->typeAtCC == 11)
            {
                for (std::size_t slot = 0; slot < 10; ++slot)
                {
                    if (shop->itemIds[slot] != item->number || shop->currentStock[slot] == 0)
                    {
                        continue;
                    }

                    const bool ownerRemoved = item->gameLimit == 0 || runtime.removeLogicalFromRoom(
                                                                          item, player->mapNumber, player->roomNumber);
                    if (ownerRemoved)
                    {
                        available = true;
                        listedPrice = shop->restockIntervalMinutes[slot];
                        selectedSlot = slot;
                    }
                    else
                    {
                        available = false;
                        status = 1;
                        // TODO: fix (native behavior): this check is unreachable
                        // because the enclosing branch requires stock to be nonzero.
                        if (shop->currentStock[slot] == 0)
                        {
                            if (runtime.diagnosticsEnabled(user))
                            {
                                runtime.append(normalWhite);
                                runtime.append("REMOVING ITEM FROM STOCK LIST.\r");
                            }
                            shop->itemIds[slot] = 0;
                            shop->dirtyAt1DC = 1;
                            shop->restockIntervalMinutes[slot] = 0;
                            shop->restockAmounts[slot] = 5;
                        }
                    }
                }
            }
            else if (shop->typeAtCC == 12)
            {
                auto *gang = runtime.gangData(gangs, player->gangNameAt6C8);
                if (!gang || runtime.sameas(gang->leader, player->name) == 0)
                {
                    status = 6;
                    available = false;
                }
                else
                {
                    if (runtime.diagnosticsEnabled(user))
                    {
                        runtime.append(normalWhite);
                        runtime.append(std::string("FOUND GANG LEADER ") + gang->leader + " MATCHES " + player->name +
                                       ".\r");
                        runtime.tell_user(user);
                    }

                    for (const auto inventoryItem : player->inventoryItems)
                    {
                        if (inventoryItem != 0 && runtime.itemHasAbility(0xb5, inventoryItem))
                        {
                            available = false;
                            status = 4;
                        }
                    }

                    const auto requiredExperience =
                        static_cast<std::uint32_t>(settings.gangHouseExperienceBase * 10000u);
                    std::uint32_t availableExperience = 0;
                    if ((gang->flagsAt50 & 8u) == 0 || status == 4)
                    {
                        if (runtime.diagnosticsEnabled(user))
                        {
                            runtime.append("GANG EXP : " + std::to_string(gang->experience) + "\r");
                            runtime.append("GANG EXP : REQ BASE (* 10000) " +
                                           std::to_string(static_cast<std::int32_t>(settings.gangHouseExperienceBase)) +
                                           "\r");
                            runtime.append("GANG EXP : REQUIRED           " +
                                           std::to_string(static_cast<std::int32_t>(requiredExperience)) + "\r");
                            runtime.tell_user(user);
                        }
                        availableExperience = gang->experience;
                    }
                    else
                    {
                        if (runtime.diagnosticsEnabled(user))
                        {
                            runtime.append("GANG EXP : USING SECONDARY FLAG.\r"
                                           "           ADJUSTING TEMP GANG EXP TO REQ "
                                           "GANG_EXP_FOR_GANGHOUSE.\r");
                            runtime.tell_user(user);
                        }
                        availableExperience = requiredExperience;
                    }

                    if (availableExperience < requiredExperience || status == 4)
                    {
                        available = false;
                        // TODO: fix (native behavior): status 4 (already owns a
                        // house) is overwritten, making its dedicated message
                        // unreachable and reporting insufficient experience.
                        status = 5;
                    }
                    else
                    {
                        for (std::size_t slot = 0; slot < 20; ++slot)
                        {
                            if (shop->itemIds[slot] != item->number || shop->currentStock[slot] == 0)
                            {
                                continue;
                            }
                            const bool ownerRemoved =
                                item->gameLimit == 0 ||
                                runtime.removeLogicalFromRoom(item, player->mapNumber, player->roomNumber);
                            if (ownerRemoved)
                            {
                                available = true;
                                listedPrice = item->baseCostAt322;
                                selectedSlot = slot;
                            }
                            else
                            {
                                available = false;
                                status = 1;
                                shop->dirtyAt1DC = 1;
                                --shop->currentStock[slot];
                            }
                        }
                    }

                    if ((player->flagsAt7D4 & 0x4000u) != 0)
                    {
                        status = 7;
                        available = false;
                    }
                }
            }
            else
            {
                for (std::size_t slot = 0; slot < 20; ++slot)
                {
                    if (shop->itemIds[slot] != item->number)
                    {
                        continue;
                    }
                    if (shop->currentStock[slot] != 0)
                    {
                        const bool ownerRemoved =
                            item->gameLimit == 0 ||
                            runtime.removeLogicalFromRoom(item, player->mapNumber, player->roomNumber);
                        if (ownerRemoved)
                        {
                            available = true;
                            listedPrice = item->baseCostAt322;
                            selectedSlot = slot;
                        }
                        else
                        {
                            available = false;
                            status = 1;
                            shop->dirtyAt1DC = 1;
                            --shop->currentStock[slot];
                        }
                    }
                    else if (shop->currentStock[slot] > 1 && runtime.itemHasAbility(0xb5, shop->itemIds[slot]))
                    {
                        // TODO: fix (native behavior): currentStock is known to be
                        // zero here, so the greater-than-one repair is unreachable.
                        shop->currentStock[slot] = 1;
                        shop->maximumStock[slot] = 1;
                        shop->restockIntervalMinutes[slot] = 0;
                        shop->restockAmounts[slot] = 0;
                        shop->restockChances[slot] = 0;
                        shop->dirtyAt1DC = 1;
                    }
                }
            }

            if (available)
            {
                const auto denomination = shop->typeAtCC == 11
                                              ? static_cast<std::uint32_t>(shop->restockAmounts[selectedSlot])
                                              : static_cast<std::uint32_t>(item->currencyIndexAt429);
                price = convert_currency(oneDenomination(listedPrice, denomination), rates);
                price = calculatePurchasePrice(price, *player, *shop);

                const auto payment = oneDenomination(price, 0);
                if (!runtime.checkCurrency(user, payment, rates))
                {
                    available = false;
                    status = 2;
                    (void)runtime.addLogicalToRoom(item, player->mapNumber, player->roomNumber);
                }
            }
        }

        if (!available && !buySpell)
        {
            const char *name = item ? item->name : query;
            switch (status)
            {
            default:
                // 0041c216 prints the query itself; an item is never found with status zero.
                runtime.append(std::string(query) + " is not a known item.\r");
                break;
            case 1:
                runtime.append(std::string("You cannot buy ") + name + " here!\r");
                break;
            case 2:
                runtime.append(std::string("You cannot afford ") + name + ".\r");
                break;
            case 4:
                runtime.append("You are already the owner of a gang house.\r");
                break;
            case 5:
                runtime.append("Your gang does not have enough experience for you to "
                               "purchase a gang house now.\r");
                break;
            case 6:
                runtime.append("You must be a gang leader to purchase a gang house deed.\r");
                break;
            case 7:
                runtime.append("Due to outstanding paper-work we are unable to provide you "
                               "with another\rproperty today. Please call back tomorrow!\r\n");
                break;
            }
            runtime.tell_user(user);
            return;
        }

        if (!available)
        {
            // TODO: fix (native behavior): buySpell is never assigned true, so
            // this internal-error branch cannot be reached.
            runtime.internal_error("buyspell", user);
            runtime.tell_user(user);
            return;
        }

        const auto itemNumber = item->number;
        if (runtime.addItemToInventory(user, item))
        {
            item = const_cast<ItemRecord *>(runtime.get_item_data(itemNumber));
            // Native dereferences the reloaded pointer without a null check.
            runtime.append(clearLine);
            runtime.append(std::string("You see ") + player->name + " buy a " + item->name + ".\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);

            runtime.append(std::string("You just bought ") + item->name + " for");
            (void)runtime.deductCurrency(user, oneDenomination(price, 0), true, currencyNames, rates);
            runtime.append(".\r");

            --shop->currentStock[selectedSlot];
            shop->dirtyAt1DC = 1;
            if (shop->typeAtCC == 11)
            {
                if (shop->currentStock[selectedSlot] == 0)
                {
                    if (runtime.diagnosticsEnabled(user))
                    {
                        runtime.append(normalWhite);
                        runtime.append("REMOVING ITEM FROM STOCK LIST.\r");
                    }
                    shop->itemIds[selectedSlot] = 0;
                    shop->dirtyAt1DC = 1;
                    shop->restockIntervalMinutes[selectedSlot] = 0;
                    shop->restockAmounts[selectedSlot] = 5;
                }
                runtime.depositGangLeadersAccount(shop, price, bankbooks);
            }
        }
        else
        {
            // TODO: fix (native behavior): failure to add the item to inventory
            // does not restore the limited item's room-owner record removed above.
        }
        runtime.tell_user(user);
    }

    const ItemRecord *BuyItemRuntime::shopItemFromName(const char *query, const ShopRecord *shop, int *matchCount,
                                                       MultipleOptions &options)
    {
        return get_shop_item_from_name(query, shop, matchCount, *this, *this, options, *this);
    }

    GangRecord *BuyItemRuntime::gangData(GangCache &gangs, const char *name)
    {
        return gangs.get_gang_data(name);
    }

    bool BuyItemRuntime::checkCurrency(int user, Currency requested, CurrencyRates rates)
    {
        return check_currency(user, requested, *this, rates) != 0;
    }

    bool BuyItemRuntime::deductCurrency(int user, Currency requested, bool describe, const CurrencyNames &names,
                                        CurrencyRates rates)
    {
        return deduct_currency(user, requested, describe, *this, *this, names, rates);
    }

    bool BuyItemRuntime::itemHasAbility(std::uint32_t ability, std::uint32_t itemNumber)
    {
        return item_has_ability(ability, itemNumber, nullptr, *this);
    }

    bool BuyItemRuntime::spellHasAbility(std::uint32_t ability, const SpellRecord &spell)
    {
        return spell_has_ability(ability, 0, &spell, *this);
    }

    void BuyItemRuntime::terminateSpell(int user, PlayerRecord &player, const SpellRecord &spell, std::int32_t value)
    {
        perform_spell_termination_player_upkeep(user, &player, &spell, value, true, *this);
    }

    bool BuyItemRuntime::removeLogicalFromRoom(ItemRecord *item, std::uint32_t map, std::uint32_t room)
    {
        return remove_logical_from_room(item, map, room, *this, *this);
    }

    bool BuyItemRuntime::addLogicalToRoom(ItemRecord *item, std::uint32_t map, std::uint32_t room)
    {
        return add_logical_to_room(item, map, room, *this, *this);
    }

    bool BuyItemRuntime::addItemToInventory(int user, ItemRecord *item)
    {
        return add_item_to_inventory(user, 0, -2, item, *this, *this, *this, *this, *this, *this);
    }

    void BuyItemRuntime::depositGangLeadersAccount(ShopRecord *shop, std::uint32_t copper, BankbookCache *bankbooks)
    {
        deposit_gangleaders_account(shop, copper, bankbooks, *this);
    }

    // 00453be1. SELL clears the LIST/paging flags before syntax validation. A
    // successful shop dispatch also stops sneaking and cancels movement state.
    bool cmd_sell(PlayerRecord *player, RoomRecords &rooms, SellCommandRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);

        if (runtime.argumentCount() == 1)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: SELL {item}\r");
            runtime.tell_user(runtime.currentUser());
            return true;
        }

        const auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->roomType != 1)
        {
            runtime.append(clearAndBrightRed);
            runtime.append("You cannot SELL if you are not in a shop!\r");
            runtime.tell_user(runtime.currentUser());
            return true;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        runtime.rstrin();
        runtime.sellItem(room->shopIdAt440, runtime.argument(1), false);
        return true;
    }

    // 0041c43c. Sell or appraise one inventory item at a shop. Stock accounting,
    // limited-item ownership and payout retain their native order and wrap rules.
    std::uint8_t SellItemRuntime::terminateMultipleMatches(std::uint8_t discard, MultipleOptions &options)
    {
        return terminate_multiple_matches(discard, options, *this);
    }

    bool SellItemRuntime::itemHasAbility(std::uint32_t ability, const ItemRecord *item)
    {
        return item_has_ability(ability, 0, item, *this);
    }

    void SellItemRuntime::cleanupCurrency(int user, CurrencyRates rates)
    {
        cleanup_currency(user, *this, rates);
    }

    bool SellItemRuntime::removeItemFromInventory(int user, std::uint32_t itemNumber, std::int32_t &uses)
    {
        return remove_item_from_inventory(user, itemNumber, &uses, nullptr, *this, *this, *this, *this);
    }

    bool SellItemRuntime::addLogicalToRoom(ItemRecord *item, std::uint32_t map, std::uint32_t room)
    {
        return add_logical_to_room(item, map, room, *this, *this);
    }

    void sell_item(std::uint32_t shopNumber, const char *query, bool appraiseOnly, MultipleOptions &options,
                   const CurrencyNames &currencyNames, SellItemRuntime &runtime, CurrencyRates rates)
    {
        auto *shop = runtime.get_shop_data(shopNumber);
        auto *player = runtime.get_player(runtime.currentUser());
        if (!shop || !player || !query)
        {
            return;
        }

        const int user = runtime.currentUser();
        if (shop->typeAtCC == 11)
        {
            runtime.append("You may not sell items to a gang shop.\r");
            runtime.tell_user(user);
            return;
        }

        std::int32_t uses = 0;
        std::int32_t matchedWords = 0;
        std::uint8_t slot = 0;
        std::int32_t matchCount = 0;
        auto *item = runtime.findItemInInventory(user, query, uses, matchedWords, slot, matchCount, 4);
        if (matchCount > 1)
        {
            runtime.terminateMultipleMatches(0, options);
            return;
        }
        runtime.terminateMultipleMatches(1, options);
        if (!item)
        {
            // One native prf: "You don't have %s to sell!\r".
            runtime.append("You don't have " + std::string(query) + " to sell!\r");
            runtime.tell_user(user);
            return;
        }

        if ((runtime.itemHasAbility(0x52, item) || runtime.itemHasAbility(0x53, item)) &&
            user_is_wearing(user, item->number, runtime))
        {
            std::int32_t copies = 0;
            for (const auto inventoryItem : player->inventoryItems)
            {
                if (inventoryItem == item->number)
                {
                    ++copies;
                }
            }
            if (copies < 2)
            {
                runtime.append(clearAndBrightRed);
                runtime.append("You may not sell that item!\r");
                runtime.tell_user(user);
                return;
            }
        }

        bool recognized = false;
        bool stockAdjusted = false;
        for (std::size_t index = 0; index < 20; ++index)
        {
            if (shop->itemIds[index] != item->number)
            {
                continue;
            }
            recognized = true;
            if (shop->currentStock[index] >= shop->maximumStock[index])
            {
                continue;
            }
            if (!appraiseOnly && shop->typeAtCC != 12)
            {
                stockAdjusted = true;
                shop->dirtyAt1DC = 1;
                ++shop->currentStock[index];
            }
            else if (shop->typeAtCC == 12)
            {
                player->flagsAt7D4 |= 0x4000;
                stockAdjusted = true;
            }
        }
        if (!recognized)
        {
            // One native prf: "You cannot sell %s here.\r".
            runtime.append("You cannot sell " + std::string(item->name) + " here.\r");
            runtime.tell_user(user);
            return;
        }

        Currency itemValue{};
        switch (item->currencyIndexAt429)
        {
        case 0:
            itemValue.copper = item->baseCostAt322;
            break;
        case 1:
            itemValue.silver = item->baseCostAt322;
            break;
        case 2:
            itemValue.gold = item->baseCostAt322;
            break;
        case 3:
            itemValue.platinum = item->baseCostAt322;
            break;
        case 4:
            itemValue.runic = item->baseCostAt322;
            break;
        default:
            break;
        }
        const auto copperValue = convert_currency(itemValue, rates);
        const auto charmMultiplier = (static_cast<std::uint32_t>(player->effectiveCharm) >> 1) + 25;
        const auto payout = static_cast<std::uint32_t>(charmMultiplier * copperValue) / 100;
        if (appraiseOnly)
        {
            const auto currencyName = proper_currency_name(static_cast<std::int32_t>(payout), 0, currencyNames);
            // One native prf: "You would get %s %s for your %s.\r" with spr("%lu", payout).
            runtime.append("You would get " + std::to_string(payout) + " " + std::string(currencyName) + " for your " +
                           std::string(item->name) + ".\r");
            runtime.tell_user(user);
            return;
        }

        player->copper += payout;
        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
        // One native prf: "You see %s sell a %s.\r".
        runtime.append("You see " + std::string(player->name) + " sell a " + std::string(item->name) + ".\r");
        runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);

        const auto currencyName = proper_currency_name(static_cast<std::int32_t>(payout), 0, currencyNames);
        // One native prf: "You sold %s for %s %s.\r" with spr("%lu", payout).
        runtime.append("You sold " + std::string(item->name) + " for " + std::to_string(payout) + " " +
                       std::string(currencyName) + ".\r");
        runtime.tell_user(user);
        runtime.cleanupCurrency(user, rates);
        (void)runtime.removeItemFromInventory(user, item->number, uses);

        if (!stockAdjusted || runtime.addLogicalToRoom(item, player->mapNumber, player->roomNumber))
        {
            return;
        }

        // Native rollback decrements every matching nonzero stock entry, even if
        // a particular entry was not incremented above.
        for (std::size_t index = 0; index < 20; ++index)
        {
            if (shop->itemIds[index] == item->number && shop->currentStock[index] != 0)
            {
                shop->dirtyAt1DC = 1;
                --shop->currentStock[index];
            }
        }
    }

    // 0045326b. Remove one or all items from a gang-owned shop. The single-item
    // branch transfers to inventory; ALL drops stock into the current room.
    std::int32_t UnstockCommandRuntime::itemAbilityValue(std::uint32_t ability, std::uint32_t itemNumber)
    {
        return get_item_ability_value(ability, itemNumber, nullptr, *this);
    }

    const ItemRecord *UnstockCommandRuntime::shopItemFromName(const char *query, const ShopRecord *shop,
                                                              int &matchCount, MultipleOptions &options)
    {
        return get_shop_item_from_name(query, shop, &matchCount, *this, *this, options, *this);
    }

    bool UnstockCommandRuntime::addItemToInventory(int user, ItemRecord *item)
    {
        return add_item_to_inventory(user, 0, -2, item, *this, *this, *this, *this, *this, *this);
    }

    int UnstockCommandRuntime::addItemToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item)
    {
        return add_item_to_room(room, map, item, false, 1, *this, *this, *this, *this);
    }

    std::uint32_t cmd_unstock(PlayerRecord *player, MultipleOptions &options, UnstockCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);

        if (runtime.argumentCount() < 2)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: UNSTOCK {item}\r");
            runtime.tell_user(user);
            return 1;
        }

        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->roomType != 1)
        {
            runtime.append(brightRed);
            runtime.append("You cannot UNSTOCK if you are not in your gangs shop!\r");
            runtime.tell_user(user);
            return 1;
        }

        auto *shop = runtime.get_shop_data(room->shopIdAt440);
        if (!shop)
        {
            // Native hazard: the DLL reads the shop type through the null pointer.
            return 1;
        }
        if (shop->typeAtCC != 11)
        {
            runtime.append(normalWhite);
            runtime.append("This is not a gang owned shop.\r");
            runtime.tell_user(user);
            return 1;
        }

        bool hasShopKey = false;
        for (const auto itemNumber : player->inventoryItems)
        {
            if (runtime.itemAbilityValue(0xb8, itemNumber) == room->gangShopKeyAbilityValueAt46E)
            {
                hasShopKey = true;
            }
        }
        if (!hasShopKey)
        {
            runtime.append(normalWhite);
            runtime.append("You do not have the correct item to unstock this shop.\r");
            runtime.tell_user(user);
            return 1;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        runtime.rstrin();

        // The DLL tests the word as a prefix of "all" (sameto), so "a" and "al" also select the ALL branch.
        if (runtime.sameto(runtime.argument(1), "all") == 0)
        {
            int matchCount = 0;
            const auto *found = runtime.shopItemFromName(runtime.argument(1), shop, matchCount, options);
            bool foundStock = false;
            std::uint16_t lowestStock = 20;
            std::size_t selectedIndex = 0;
            if (found)
            {
                for (std::size_t index = 0; index < 10; ++index)
                {
                    if (shop->itemIds[index] == found->number && shop->currentStock[index] != 0)
                    {
                        foundStock = true;
                        if (shop->currentStock[index] <= lowestStock)
                        {
                            lowestStock = shop->currentStock[index];
                            selectedIndex = index;
                        }
                    }
                    else if (runtime.diagnosticsEnabled(user) && shop->itemIds[index] == found->number)
                    {
                        runtime.append(normalWhite);
                        runtime.append("FOUND ITEM IN STOCK.\r");
                        if (shop->currentStock[index] == 0)
                        {
                            runtime.append(normalWhite);
                            runtime.append("STOCK LEVEL 0\r");
                        }
                    }
                }
            }

            bool removed = false;
            if (foundStock && runtime.addItemToInventory(user, const_cast<ItemRecord *>(found)))
            {
                removed = true;
                runtime.append(clearLine);
                // One native prf: "You see %s remove a %s from the shops stock.\r".
                runtime.append("You see " + std::string(player->name) + " remove a " + std::string(found->name) +
                               " from the shops stock.\r");
                runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
                runtime.append(normalWhite);
                // One native prf: "You remove %s from the shops stock.\r".
                runtime.append("You remove " + std::string(found->name) + " from the shops stock.\r");
                runtime.tell_user(user);

                shop->dirtyAt1DC = 1;
                --shop->currentStock[selectedIndex];
                if (shop->currentStock[selectedIndex] == 0)
                {
                    if (runtime.diagnosticsEnabled(user))
                    {
                        runtime.append(normalWhite);
                        runtime.append("REMOVING ITEM FROM STOCK LIST.\r");
                    }
                    shop->itemIds[selectedIndex] = 0;
                    shop->restockIntervalMinutes[selectedIndex] = 0;
                }
            }
            if (!removed)
            {
                runtime.append(normalWhite);
                runtime.append("This item is not currently in stock.\r");
                runtime.tell_user(user);
            }
            return 1;
        }

        bool removedAny = false;
        for (std::size_t index = 0; index < 10; ++index)
        {
            const auto itemNumber = shop->itemIds[index];
            while (shop->currentStock[index] != 0)
            {
                --shop->currentStock[index];
                (void)runtime.addItemToRoom(room->roomNumber, room->mapNumber, itemNumber);
                removedAny = true;
            }
            shop->itemIds[index] = 0;
            shop->restockIntervalMinutes[index] = 0;
        }

        if (removedAny)
        {
            runtime.append("You remove all the items from your shop and place them on the floor.\r");
            runtime.tell_user(user);
            // One native prf: "You see %s remove all items from the gang shop and place them on the floor.\r".
            runtime.append("You see " + std::string(player->name) +
                           " remove all items from the gang shop and place them on the floor.\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
        }
        else
        {
            runtime.append("There are no stocked items to remove.\r");
            runtime.tell_user(user);
        }
        shop->dirtyAt1DC = 1;
        return 1;
    }

    // 00452b1e. STOCK checks the gang-shop key, then adds an inventory item to the
    // shop's stock list and optionally updates its price and currency.
    bool StockCommandRuntime::itemHasAbilityByNumber(std::uint32_t ability, std::uint32_t itemNumber)
    {
        return item_has_ability(ability, itemNumber, nullptr, *this);
    }

    std::int32_t StockCommandRuntime::itemAbilityValue(std::uint32_t ability, std::uint32_t itemNumber)
    {
        return get_item_ability_value(ability, itemNumber, nullptr, *this);
    }

    bool StockCommandRuntime::itemHasAbility(std::uint32_t ability, const ItemRecord *item)
    {
        return item_has_ability(ability, 0, item, *this);
    }

    const ItemRecord *StockCommandRuntime::findItemInInventory(int user, char *query, std::int32_t &uses,
                                                               int &matchedWords, std::uint8_t &slot, int &matchCount,
                                                               std::uint32_t flags, MultipleOptions &options)
    {
        return find_item_in_inventory(user, query, &uses, &matchedWords, &slot, &matchCount, flags, options, *this);
    }

    std::uint8_t StockCommandRuntime::terminateMultipleMatches(std::uint8_t discard, MultipleOptions &options)
    {
        return terminate_multiple_matches(discard, options, *this);
    }

    bool StockCommandRuntime::removeItemFromInventory(int user, std::uint32_t itemNumber, std::int32_t &uses)
    {
        return remove_item_from_inventory(user, itemNumber, &uses, nullptr, *this, *this, *this,
                                          static_cast<ItemOwnerRuntime &>(*this));
    }

    namespace
    {
        // The imported _atol as STOCK sees it: leading white space, one optional sign, decimal digits accumulated in a
        // DWORD that wraps instead of clamping.
        std::int32_t stockAtol(const char *text)
        {
            const auto *cursor = reinterpret_cast<const unsigned char *>(text);
            while (*cursor == ' ' || (*cursor >= 9 && *cursor <= 13))
            {
                ++cursor;
            }
            const bool negative = *cursor == '-';
            if (negative || *cursor == '+')
            {
                ++cursor;
            }
            std::uint32_t bits = 0;
            while (*cursor >= '0' && *cursor <= '9')
            {
                bits = bits * 10u + static_cast<std::uint32_t>(*cursor - '0');
                ++cursor;
            }
            if (negative)
            {
                bits = 0u - bits;
            }
            return static_cast<std::int32_t>(bits);
        }
    } // namespace

    std::uint32_t cmd_stock(PlayerRecord *player, MultipleOptions &options, StockCommandRuntime &runtime)
    {
        std::int32_t hasShopKey = 0;
        int matchCount = 0;
        int slotFound = 0;
        int priceWasProvided = 0;
        if (!player)
        {
            return 0;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        const int user = runtime.currentUser();
        if (runtime.argumentCount() < 2)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: STOCK {item} {price} {currency}\r");
            runtime.tell_user(user);
            return 1;
        }

        std::uint16_t price = 0;
        std::int16_t currencyChoice = 5;
        std::int32_t uses;
        int matchedWords;
        std::uint8_t matchedSlot;
        int shopSlot = 0;
        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->roomType != 1)
        {
            runtime.append(brightRed);
            runtime.append("You cannot STOCK if you are not in your gangs shop!\r");
            runtime.tell_user(user);
            return 1;
        }

        // The DLL dereferences get_shop_data's result without checking it.
        auto *shop = runtime.get_shop_data(room->shopIdAt440);
        if (shop->typeAtCC != 11)
        {
            runtime.append(normalWhite);
            runtime.append("This is not a gang owned shop.\r");
            runtime.tell_user(user);
            return 1;
        }

        for (const auto itemNumber : player->inventoryItems)
        {
            if (runtime.itemHasAbilityByNumber(0xb8, itemNumber) &&
                runtime.itemAbilityValue(0xb8, itemNumber) == room->gangShopKeyAbilityValueAt46E)
            {
                hasShopKey = 1;
            }
        }
        if (hasShopKey == 0)
        {
            runtime.append(normalWhite);
            runtime.append("You do not have the correct item to stock this shop.\r");
            runtime.tell_user(user);
            return 1;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        runtime.rstrin();
        const auto *item = runtime.findItemInInventory(user, runtime.argument(1), uses, matchedWords, matchedSlot,
                                                       matchCount, 4, options);
        (void)runtime.terminateMultipleMatches(1, options);
        if (!item)
        {
            return 1;
        }

        if (item->gameLimit != 0)
        {
            runtime.append(clearAndBrightRed);
            runtime.append("You may not stock limited items!\r");
            runtime.tell_user(user);
            return 1;
        }
        if ((runtime.itemHasAbility(0x52, item) || runtime.itemHasAbility(0x53, item)) &&
            user_is_wearing(user, item->number, runtime))
        {
            int copies = 0;
            for (const auto itemNumber : player->inventoryItems)
            {
                if (itemNumber == item->number)
                {
                    ++copies;
                }
            }
            if (copies < 2)
            {
                runtime.append(clearAndBrightRed);
                runtime.append("You may not stock that item!\r");
                runtime.tell_user(user);
                return 1;
            }
        }
        if (runtime.itemHasAbility(100, item))
        {
            runtime.append(clearAndBrightRed);
            runtime.append("You may not stock that item!\r");
            runtime.tell_user(user);
            return 1;
        }
        if (item->nonDroppableAt428 != 0)
        {
            runtime.append(clearAndBrightRed);
            runtime.append("You may not stock that item!\r");
            runtime.tell_user(user);
            return 1;
        }

        for (int index = 0; index < 10; ++index)
        {
            if (runtime.stockDiagnosticsEnabled(user))
            {
                const auto formatted = runtime.sprStockItemNumber(shop->itemIds[index]);
                runtime.prfGangShopSlot(index, formatted);
            }
            if (item->number == shop->itemIds[index] && shop->currentStock[index] < 0x14 && slotFound == 0)
            {
                slotFound = 1;
                shop->dirtyAt1DC = 1;
                ++shop->currentStock[index];
                shopSlot = index;
            }
        }
        if (slotFound == 0)
        {
            for (int index = 0; index < 10; ++index)
            {
                if (shop->itemIds[index] == 0 && slotFound == 0)
                {
                    shop->itemIds[index] = item->number;
                    shop->currentStock[index] = 1;
                    slotFound = 1;
                    shopSlot = index;
                }
            }
        }

        if (runtime.argumentCount() > 1 && slotFound != 0)
        {
            currencyChoice = 5;
            for (int index = 0; index < 5; ++index)
            {
                const auto &plural = runtime.currencyNames().plural[static_cast<std::size_t>(index)];
                // The DLL strcpy's this label into a 22-byte local, calls strtok(local, " ") and compares the LOCAL
                // (not the token): leading spaces stay and the NUL lands after the first word; a label that is empty
                // or all spaces is compared unchanged. The configured fifth name can exceed that buffer natively (stack
                // corruption, see the method notes); the copy here is unbounded.
                const auto firstNonSpace = plural.find_first_not_of(' ');
                const auto tokenEnd =
                    firstNonSpace == std::string::npos ? std::string::npos : plural.find(' ', firstNonSpace);
                const std::string currencyToken(plural.substr(0, tokenEnd));
                if (static_cast<SpellbookSearchPrimitives &>(runtime).sameas(
                        runtime.argument(static_cast<std::size_t>(runtime.argumentCount() - 1)),
                        currencyToken.c_str()) != 0)
                {
                    currencyChoice = static_cast<std::int16_t>(index);
                }
            }

            const int lastArgument = runtime.argumentCount() - 1;
            const char *priceArgument =
                runtime.argument(static_cast<std::size_t>(currencyChoice == 5 ? lastArgument : lastArgument - 1));
            price = static_cast<std::uint16_t>(stockAtol(priceArgument));
            if (price == 0)
            {
                auto &text = static_cast<SpellbookSearchPrimitives &>(runtime);
                if (text.sameas(priceArgument, "free") != 0)
                {
                    priceWasProvided = 1;
                }
                else if (text.sameas(priceArgument, "0") != 0)
                {
                    priceWasProvided = 1;
                }
            }
            else
            {
                priceWasProvided = 1;
            }
            if (price == 0)
            {
                price = 0;
            }
            if (price > 9999)
            {
                price = 9999;
            }
        }

        if (priceWasProvided == 0 || slotFound == 0)
        {
            if (priceWasProvided == 0 && slotFound != 0)
            {
                shop->restockIntervalMinutes[shopSlot] = item->baseCostAt322;
            }
        }
        else
        {
            shop->restockIntervalMinutes[shopSlot] = price;
            shop->dirtyAt1DC = 1;
        }
        if (currencyChoice == 5 || slotFound == 0)
        {
            if (currencyChoice == 5 && slotFound != 0)
            {
                shop->restockAmounts[shopSlot] = item->currencyIndexAt429;
                shop->dirtyAt1DC = 1;
            }
        }
        else
        {
            shop->restockAmounts[shopSlot] = static_cast<std::uint16_t>(currencyChoice);
            shop->dirtyAt1DC = 1;
        }

        if (slotFound != 0)
        {
            std::strcpy(shop->gangLeaderAccountAt128, player->bbsName);
            shop->dirtyAt1DC = 1;
        }
        if (slotFound == 0)
        {
            runtime.append(normalWhite);
            runtime.append("No more new items may be stocked in this shop.\r");
            runtime.tell_user(user);
        }
        else
        {
            runtime.append(normalWhite);
            // One native prf: "You add the %s to your shops stock.\r".
            runtime.append("You add the " + std::string(item->name) + " to your shops stock.\r");
            runtime.tell_user(user);
            (void)runtime.removeItemFromInventory(user, item->number, uses);
            runtime.append(clearLine);
            // One native prf: "You see %s add a %s to the shops stock.\r".
            runtime.append("You see " + std::string(player->name) + " add a " + std::string(item->name) +
                           " to the shops stock.\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
        }
        if (slotFound != 0)
        {
            shop->dirtyAt1DC = 1;
        }
        return 1;
    }

    // 004539b7. A room special-command block may augment a normal shop purchase
    // or implement BUY completely outside a shop. Its false return is propagated.
    bool cmd_buy(PlayerRecord *player, RoomRecords &rooms, BuyCommandRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        const int user = runtime.currentUser();
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        if (runtime.argumentCount() == 1)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: BUY {item}\r");
            runtime.tell_user(user);
            return true;
        }

        auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        if (!room)
        {
            runtime.append(clearAndBrightRed);
            runtime.append("You cannot BUY if you are not in a shop!\r");
            runtime.tell_user(user);
            return true;
        }

        const auto runSpecial = [&]()
        {
            if (!runtime.performSpecialCommand(user, room->specialCommandText))
            {
                return false;
            }
            runtime.prfPrompt(user);
            runtime.tell_user(user);
            runtime.resetMessageBlock();
            if (runtime.bufferDiagnosticsEnabled() && runtime.diagnosticMode(user) == 3)
            {
                runtime.displayBufferStatistics();
            }
            return true;
        };

        if (room->roomType != 1)
        {
            if (runtime.sameas(runtime.argument(1), "room") != 0)
            {
                runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
                runtime.append("If you are a gang leader you may lease a Gang House.\r");
                runtime.tell_user(user);
                return true;
            }
            if (room->specialCommandText == 0)
            {
                runtime.append(clearAndBrightRed);
                runtime.append("You cannot BUY if you are not in a shop!\r");
                runtime.tell_user(user);
                return true;
            }
            return runSpecial();
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        runtime.rstrin();
        runtime.buyItem(room->shopIdAt440, runtime.argument(1));
        if (room->specialCommandText != 0)
        {
            return runSpecial();
        }
        return true;
    }

    // 00468431. With no item argument EQUIP is the inventory display command.
    // Otherwise it finishes the native multiple-match output before deciding
    // whether the selected item is a weapon or armour/general equipment.
    bool cmd_equip(PlayerRecord *player, MultipleOptions &options, EquipCommandRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        if (runtime.argumentCount() == 1)
        {
            runtime.displayInventoryItems(runtime.currentUser());
            return true;
        }

        runtime.rstrin();
        std::uint32_t matchState = 0;
        auto *item = runtime.findUnequippedInventoryItem(runtime.currentUser(), runtime.argument(1), matchState, 8);
        terminate_multiple_matches(1, options, runtime);
        if (!item)
        {
            runtime.append(std::string("You do not have ") + runtime.argument(1) + " left unequipped.\r");
            runtime.tell_user(runtime.currentUser());
            return true;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        if (item->typeAt2F4 == 1)
        {
            runtime.readyWeapon(runtime.currentUser(), runtime.argument(1), *item);
        }
        else
        {
            runtime.wearArmour(runtime.currentUser(), runtime.argument(1), *item);
        }
        return true;
    }

} // namespace wccmmud
