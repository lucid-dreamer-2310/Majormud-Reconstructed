#include "item_inventory_methods.hpp"

#include "equipment_methods.hpp"

#include <cctype>
#include <cstdio>
#include <limits>
#include <string>

namespace wccmmud
{
    namespace
    {

        std::int32_t signed32(std::uint32_t value)
        {
            static_assert(std::numeric_limits<std::int32_t>::min() == -2147483647 - 1);
            if (value <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
            {
                return static_cast<std::int32_t>(value);
            }
            return static_cast<std::int32_t>(static_cast<std::int64_t>(value) - 0x100000000LL);
        }

        void normalize_uses(std::int16_t defaultUses, std::uint8_t retainAfterUses, std::int16_t &uses)
        {
            if (defaultUses != -1 && uses < 0)
            {
                uses = defaultUses;
            }
            else if (defaultUses == -1 && uses != -1)
            {
                uses = -1;
            }
            else if (defaultUses < uses)
            {
                uses = defaultUses;
            }
            else if (defaultUses != -1 && uses == 0 && retainAfterUses == 0)
            {
                uses = 1;
            }
        }

    } // namespace

    // 0041b111. The item pointer is used only when itemNumber is zero; a nonzero
    // number makes the DLL reload the record through get_item_data.
    bool add_item_to_inventory(int user, std::uint32_t itemNumber, std::int32_t uses, ItemRecord *suppliedItem,
                               PlayerRecords &players, ItemRecords &items, UserAbilities &abilities,
                               RecordDatabase &database, ItemOwnerRuntime &runtime, BufferedGameOutput &output)
    {
        auto *player = players.get_player(user);
        auto *item = suppliedItem;
        if (itemNumber != 0)
        {
            item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
        }
        if (!player || !item)
        {
            return false;
        }

        itemNumber = item->number;
        if (!add_logical_to_user(item, player->bbsName, database, runtime))
        {
            output.append("A strange force stops you from getting this item.\r");
            return false;
        }

        const std::uint32_t totalWeight =
            get_coin_weight(-1, player, players) + item->weightAt2F2 + player->carriedItemWeight;
        const auto maximumWeight = get_max_weight(-1, player, players, abilities);
        if (signed32(totalWeight) > signed32(maximumWeight))
        {
            item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
            output.append("You cannot carry that much!\r");
            remove_logical_from_user(item, player->bbsName, database, runtime);
            return false;
        }

        item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
        bool inserted = false;
        if (item->typeAt2F4 == 7)
        {
            if (player->maximumKeysAt330 > 50)
            {
                player->maximumKeysAt330 = 50;
            }
            for (std::size_t slot = 0; slot < player->maximumKeysAt330 && !inserted; ++slot)
            {
                if (player->keyItems[slot] != 0)
                {
                    continue;
                }
                player->keyItems[slot] = itemNumber;
                player->keyUses[slot] = uses == -2 ? item->defaultUsesAt31E : static_cast<std::int16_t>(uses);
                inserted = true;
            }
        }
        else
        {
            for (std::size_t slot = 0; slot < 100 && !inserted; ++slot)
            {
                if (player->inventoryItems[slot] != 0)
                {
                    continue;
                }
                player->inventoryItems[slot] = itemNumber;
                player->inventoryUses[slot] = uses == -2 ? item->defaultUsesAt31E : static_cast<std::int16_t>(uses);
                inserted = true;
            }
        }

        if (inserted)
        {
            player->carriedItemWeight = static_cast<std::uint16_t>(player->carriedItemWeight + item->weightAt2F2);
            return true;
        }

        remove_logical_from_user(item, player->bbsName, database, runtime);
        output.append("You cannot carry that much!\r");
        return false;
    }

    // 0041b2c8. A caller may pass -1 and supply a player record directly. Any
    // other user number replaces that pointer with get_player's result.
    bool remove_item_from_inventory(int user, std::uint32_t itemNumber, std::int32_t *uses,
                                    PlayerRecord *suppliedPlayer, PlayerRecords &players, ItemRecords &items,
                                    RecordDatabase &database, ItemOwnerRuntime &runtime)
    {
        auto *item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
        auto *player = user == -1 ? suppliedPlayer : players.get_player(user);
        if (!player || !item || !uses)
        {
            return false;
        }

        bool removed = false;
        for (std::size_t slot = 0; slot < 100 && !removed; ++slot)
        {
            if (player->inventoryItems[slot] != itemNumber)
            {
                continue;
            }

            if (item->typeAt2F4 == 6 && player->lightItemSlotAt6BA == static_cast<std::int8_t>(slot))
            {
                player->lightItemSlotAt6BA = -1;
                const auto light = get_item_ability_value(0x36, 0, item, items);
                player->lightAtCC = static_cast<std::int16_t>(player->lightAtCC - light);
            }

            *uses = player->inventoryUses[slot];
            player->carriedItemWeight = static_cast<std::uint16_t>(player->carriedItemWeight - item->weightAt2F2);
            player->inventoryItems[slot] = 0;
            player->inventoryUses[slot] = -1;
            removed = true;

            bool anotherCopy = false;
            for (const auto inventoryItem : player->inventoryItems)
            {
                if (inventoryItem == itemNumber)
                {
                    anotherCopy = true;
                }
            }

            if (player->weaponHand == itemNumber && !anotherCopy)
            {
                unequip_apply_item_abilities(user, player, item);
                player->weaponHand = 0;
            }
            for (std::size_t worn = 0; worn < 20; ++worn)
            {
                if (player->wornItems[worn] != itemNumber)
                {
                    continue;
                }
                anotherCopy = false;
                for (const auto inventoryItem : player->inventoryItems)
                {
                    if (inventoryItem == itemNumber)
                    {
                        anotherCopy = true;
                    }
                }
                if (anotherCopy)
                {
                    continue;
                }
                unequip_apply_item_abilities(user, player, item);
                player->wornItems[worn] = 0;
                player->wornItemUsesAt67C[worn] = -1;
            }
        }

        if (!removed)
        {
            *uses = 0;
            if (player->maximumKeysAt330 > 50)
            {
                player->maximumKeysAt330 = 50;
            }
            for (std::size_t slot = 0; slot < player->maximumKeysAt330 && !removed; ++slot)
            {
                if (player->keyItems[slot] != itemNumber)
                {
                    continue;
                }
                *uses = player->keyUses[slot];
                player->carriedItemWeight = static_cast<std::uint16_t>(player->carriedItemWeight - item->weightAt2F2);
                player->keyItems[slot] = 0;
                player->keyUses[slot] = -2;
                removed = true;
            }
        }

        if (removed)
        {
            remove_logical_from_user(item, player->bbsName, database, runtime);
        }
        return removed;
    }

    // 0046f064. Recomputes item-only weight and repairs use counters loaded from
    // older or inconsistent records. Coin weight is added only by the final
    // encumbrance calculation.
    void update_weight_carried(PlayerRecord &player, int user, PlayerRecords &players, ItemRecords &items,
                               UserAbilities &abilities, RecordDatabase &database)
    {
        player.carriedItemWeight = 0;
        for (std::size_t slot = 0; slot < 100; ++slot)
        {
            const auto itemNumber = player.inventoryItems[slot];
            if (itemNumber == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(itemNumber);
            if (!item)
            {
                char message[96]{};
                std::snprintf(message, sizeof message, "udpate_weight: Item not found: %d",
                              static_cast<std::int32_t>(itemNumber));
                database.internal_error(message, user);
                player.inventoryItems[slot] = 0;
                player.inventoryUses[slot] = -1;
                continue;
            }
            player.carriedItemWeight = static_cast<std::uint16_t>(player.carriedItemWeight + item->weightAt2F2);
            normalize_uses(item->defaultUsesAt31E, item->retainAfterUsesAt42A, player.inventoryUses[slot]);
        }

        for (std::size_t slot = 0; slot < 50; ++slot)
        {
            const auto itemNumber = player.keyItems[slot];
            if (itemNumber == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(itemNumber);
            if (!item)
            {
                player.keyItems[slot] = 0;
                player.keyUses[slot] = -2;
                char message[96]{};
                // The DLL clears the key ID before formatting this diagnostic.
                std::snprintf(message, sizeof message, "udpate_weight: Key not found: %d",
                              static_cast<std::int32_t>(player.keyItems[slot]));
                database.internal_error(message, user);
                continue;
            }
            player.carriedItemWeight = static_cast<std::uint16_t>(player.carriedItemWeight + item->weightAt2F2);
            normalize_uses(item->defaultUsesAt31E, item->retainAfterUsesAt42A, player.keyUses[slot]);
        }
        get_encumbrance_percent(-1, &player, players, abilities);
    }

    // 0046a8d5. Visible items are searched first, followed by hidden items. The
    // local first ID suppresses repeats of only that first item, rather than every
    // duplicate ID in the room arrays.
    const ItemRecord *find_item_in_room(std::uint32_t roomNumber, std::uint32_t mapNumber, const char *query,
                                        bool &hiddenMatch, std::int32_t &uses, bool &revealedHidden,
                                        std::int32_t &matchCount, RoomRecords &rooms, ItemRecords &items,
                                        TextPrimitives &text, MultipleOptions &options, BufferedGameOutput &output)
    {
        return find_item_in_room(roomNumber, mapNumber, query, hiddenMatch, &uses, &revealedHidden, &matchCount, rooms,
                                 items, text, options, output);
    }

    const ItemRecord *find_item_in_room(std::uint32_t roomNumber, std::uint32_t mapNumber, const char *query,
                                        bool &hiddenMatch, std::int32_t *uses, bool *revealedHidden,
                                        std::int32_t *matchCount, RoomRecords &rooms, ItemRecords &items,
                                        TextPrimitives &text, MultipleOptions &options, BufferedGameOutput &output)
    {
        auto *room = rooms.get_room_data(roomNumber, mapNumber);
        hiddenMatch = false;
        if (!room || !query || !uses || !revealedHidden || !matchCount)
        {
            return nullptr;
        }
        *revealedHidden = false;
        hiddenMatch = false;

        std::uint32_t firstItem = 0;
        for (std::size_t slot = 0; slot < 17; ++slot)
        {
            const auto itemNumber = room->visibleItemIdsAt470[slot];
            if (itemNumber == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(itemNumber);
            if (!item || h_ljnsame(query, item->name, text) == 0 || firstItem == item->number)
            {
                continue;
            }

            *matchCount = signed32(static_cast<std::uint32_t>(*matchCount) + 1u);
            if (*matchCount == 1)
            {
                firstItem = item->number;
                *uses = room->visibleItemUsesAt4B4[slot];
            }
            add_multiple_option(item->name, options, output);
            if (text.sameas(query, item->name) != 0)
            {
                *matchCount = 0;
                *uses = room->visibleItemUsesAt4B4[slot];
                return item;
            }
        }

        for (std::size_t slot = 0; slot < 15; ++slot)
        {
            const auto itemNumber = room->hiddenItemIdsAt4D8[slot];
            if (itemNumber == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(itemNumber);
            if (!item || h_ljnsame(query, item->name, text) == 0 || firstItem == item->number)
            {
                continue;
            }

            hiddenMatch = true;
            *matchCount = signed32(static_cast<std::uint32_t>(*matchCount) + 1u);
            if (*matchCount == 1)
            {
                firstItem = item->number;
                *uses = room->hiddenItemUsesAt514[slot];
            }

            const auto revealBit = std::uint32_t{1} << slot;
            if ((room->searchStateAt568 & revealBit) != 0 || item->visibilityAt39E == 0)
            {
                *revealedHidden = true;
                add_multiple_option(item->name, options, output);
                *matchCount = 0;
                *uses = room->hiddenItemUsesAt514[slot];
                return item;
            }
            if (text.sameas(query, item->name) != 0)
            {
                *matchCount = 0;
                *uses = room->hiddenItemUsesAt514[slot];
                return item;
            }
        }

        return firstItem == 0 ? nullptr : items.get_item_data(firstItem);
    }

    // 0046a19c. Inventory is searched before the separate key list. The first
    // accepted item number is retained while matches accumulate; an exact name
    // later overrides it and resets the count to zero at return.
    const ItemRecord *find_item_in_inventory(int user, char *query, std::int32_t *uses, int *matchedWords,
                                             std::uint8_t *slot, int *matchCount, std::uint32_t flags,
                                             MultipleOptions &options, InventorySearchRuntime &runtime)
    {
        auto count = InventorySearchCount::bind(matchCount);
        return find_item_in_inventory(user, query, uses, matchedWords, slot, count, flags, options, runtime);
    }

    const ItemRecord *find_item_in_inventory(int user, char *query, std::int32_t *uses, int *matchedWords,
                                             std::uint8_t *slot, InventorySearchCount &matchCount, std::uint32_t flags,
                                             MultipleOptions &options, InventorySearchRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        if (!player || !query || !uses || !matchedWords || !slot || matchCount.isNull())
        {
            return nullptr;
        }

        const int initialCount = matchCount.read();
        const int firstCount = signed32(static_cast<std::uint32_t>(initialCount) + 1u);
        *uses = 0;
        *slot = 0xff;
        std::uint32_t selectedNumber = 0;
        bool exact = false;
        bool matched = false;
        int inventoryShortenings = 0;
        const auto trace = [&](auto &&line)
        {
            if (runtime.searchDiagnosticsEnabled(runtime.currentUser()))
            {
                runtime.reportInventorySearch(line());
            }
        };
        const auto restoreWords = [&](int count)
        {
            char *cursor = query;
            while (count-- > 0)
            {
                while (*cursor != '\0')
                {
                    ++cursor;
                }
                *cursor++ = ' ';
            }
        };
        const auto countQueryWords = [&]
        {
            int count = 1;
            for (const char *cursor = query; *cursor; ++cursor)
            {
                if (cursor[1] != '\0' && std::isspace(static_cast<unsigned char>(cursor[1])) != 0)
                {
                    ++count;
                }
            }
            return count;
        };

        char *last = query;
        int passes = 0;
        do
        {
            ++passes;
            for (std::size_t index = 0; index < 100 && !exact; ++index)
            {
                const auto number = player->inventoryItems[index];
                if (number == 0)
                {
                    continue;
                }
                const auto *item = runtime.get_item_data(number);
                if (!item)
                {
                    runtime.reportMissingInventoryItem(user, player->inventoryItems[index]);
                    player->inventoryItems[index] = 0;
                    continue;
                }
                if (ljnsame(query, item->name, runtime) == 0)
                {
                    continue;
                }

                bool allowed = true;
                if ((flags & 0x100u) != 0 && item->typeAt2F4 != 4)
                {
                    allowed = false;
                }
                if ((flags & 0x200u) != 0 && item->typeAt2F4 != 5)
                {
                    allowed = false;
                }
                if ((flags & 0x400u) != 0 && item->typeAt2F4 != 6)
                {
                    allowed = false;
                }
                if ((flags & 8u) != 0)
                {
                    trace([&] { return std::string("only unworn, looking at: ") + item->name; });
                    for (const auto worn : player->wornItems)
                    {
                        if (worn == item->number)
                        {
                            allowed = false;
                        }
                    }
                    if (player->lightItemSlotAt6BA == static_cast<int>(index))
                    {
                        trace([&] { return std::string("only unworn, found ") + item->name + " as a light source"; });
                        allowed = false;
                    }
                    if (player->weaponHand == item->number)
                    {
                        trace([&] { return std::string("only unworn, found ") + item->name + " as a current weapon"; });
                        allowed = false;
                    }
                }
                else if ((flags & 0x40u) != 0)
                {
                    trace([&] { return std::string("only worn, looking at: ") + item->name; });
                    allowed = false; // native worn matches override type filters
                    for (std::size_t wornSlot = 0; wornSlot < 20; ++wornSlot)
                    {
                        if (player->wornItems[wornSlot] == item->number)
                        {
                            trace(
                                [&] {
                                    return std::string("only worn, found ") + item->name + " at " +
                                           std::to_string(wornSlot);
                                });
                            allowed = true;
                        }
                    }
                    if (player->lightItemSlotAt6BA == static_cast<int>(index))
                    {
                        trace([&] { return std::string("only worn, found ") + item->name + " as a light source"; });
                        allowed = true;
                    }
                    if (player->weaponHand == item->number)
                    {
                        trace([&] { return std::string("only worn, found ") + item->name + " as a current weapon"; });
                        allowed = true;
                    }
                }
                if (!allowed)
                {
                    trace([&] { return std::string("cannot use: ") + item->name; });
                    continue;
                }
                if (selectedNumber == item->number)
                {
                    continue;
                }
                matched = true;
                matchCount.write(signed32(static_cast<std::uint32_t>(matchCount.read()) + 1u));
                if (matchCount.read() == firstCount)
                {
                    selectedNumber = item->number;
                    *slot = static_cast<std::uint8_t>(index);
                    *uses = player->inventoryUses[index];
                }
                add_multiple_option(item->name, options, runtime);
                if (runtime.sameas(query, item->name) != 0)
                {
                    selectedNumber = item->number;
                    *slot = static_cast<std::uint8_t>(index);
                    *uses = player->inventoryUses[index];
                    exact = true;
                }
            }
            if (!matched)
            {
                last = runtime.lastWord(query);
                if (last && last != query)
                {
                    last[-1] = '\0';
                    ++inventoryShortenings;
                }
            }
        } while (!matched && last != query && passes < 50);
        if (exact || matchCount.read() == firstCount)
        {
            *matchedWords = countQueryWords();
        }
        restoreWords(inventoryShortenings);

        if (!exact)
        {
            if (player->maximumKeysAt330 > 50)
            {
                player->maximumKeysAt330 = 50;
            }
            matched = false;
            int keyShortenings = 0;
            passes = 0;
            last = query;
            do
            {
                ++passes;
                for (int index = 0; index < player->maximumKeysAt330 && !exact; ++index)
                {
                    const auto number = player->keyItems[index];
                    if (number == 0)
                    {
                        continue;
                    }
                    const auto *item = runtime.get_item_data(number);
                    if (!item)
                    {
                        player->keyItems[index] = 0;
                        player->keyUses[index] = -2;
                        continue;
                    }
                    if (ljnsame(query, item->name, runtime) == 0 || selectedNumber == item->number)
                    {
                        continue;
                    }
                    matched = true;
                    matchCount.write(signed32(static_cast<std::uint32_t>(matchCount.read()) + 1u));
                    if (matchCount.read() == firstCount)
                    {
                        selectedNumber = item->number;
                        *uses = player->keyUses[index];
                    }
                    if (keyShortenings < inventoryShortenings)
                    {
                        inventoryShortenings = 0;
                        matchCount.write(firstCount);
                        selectedNumber = item->number;
                        *uses = player->keyUses[index];
                        terminate_multiple_matches(1, options, runtime);
                    }
                    add_multiple_option(item->name, options, runtime);
                    if (runtime.sameas(query, item->name) != 0)
                    {
                        selectedNumber = item->number;
                        *uses = player->keyUses[index];
                        exact = true;
                    }
                }
                if (!matched)
                {
                    if (keyShortenings == inventoryShortenings)
                    {
                        matched = true;
                    }
                    else
                    {
                        last = runtime.lastWord(query);
                        if (last && last != query)
                        {
                            last[-1] = '\0';
                            ++keyShortenings;
                        }
                    }
                }
            } while (!matched && last != query && passes < 50);
            if (exact || matchCount.read() == firstCount)
            {
                *matchedWords = countQueryWords();
            }
            restoreWords(keyShortenings);
        }

        const auto *selected = selectedNumber ? runtime.get_item_data(selectedNumber) : nullptr;
        if (exact && selected && matchCount.read() != initialCount)
        {
            matchCount.write(0);
        }
        trace(
            [&]
            {
                return std::string("find item result: ") + std::to_string(matchCount.read()) + "/" +
                       std::to_string(signed32(selected ? selected->number : 0xffffffffu));
            });
        return selected;
    }

} // namespace wccmmud
