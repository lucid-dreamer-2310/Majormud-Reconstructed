#include "inventory_display_methods.hpp"

#include <array>
#include <string>

namespace wccmmud
{
    namespace
    {

        struct ItemCount
        {
                std::uint32_t id = 0;
                std::int16_t count = 0;
        };

        constexpr std::array<const char *, 20> wearLocations{
            "Nowhere", "Worn",  "Head",     "Hands",  "Finger", "Feet", "Arms", "Back",  "Neck", "Legs",
            "Waist",   "Torso", "Off-Hand", "Finger", "Wrist",  "Ears", "Worn", "Wrist", "Eyes", "Face"};
        constexpr auto white = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto clear = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto green = "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr auto cyan = "\x1b[[\x1b[36m| \b \b \b]";

    } // namespace

    // 0043987d. Inventory IDs are grouped first, then worn, readied, and weapon
    // entries consume copies before the remaining grouped items are printed.
    void display_inventory_items(int playerUser, const CurrencyNames &names, CurrencyRates rates,
                                 InventoryDisplayRuntime &runtime)
    {
        auto *player = runtime.get_player(playerUser);
        if (!player)
        {
            return;
        }
        std::array<ItemCount, 100> grouped{};
        std::size_t groupedSize = 0;
        for (const auto itemId : player->inventoryItems)
        {
            if (itemId == 0)
            {
                continue;
            }
            std::size_t index = 0;
            while (index < groupedSize && grouped[index].id != itemId)
            {
                ++index;
            }
            if (index == groupedSize)
            {
                grouped[groupedSize++] = {itemId, 1};
            }
            else
            {
                ++grouped[index].count;
            }
        }

        const int outputUser = runtime.currentUser();
        runtime.setTerminalWidth(outputUser, 0x4f);
        runtime.append(white);
        runtime.append(clear);
        runtime.append("You are carrying ");
        bool listedAny = false;
        const auto separator = [&]
        {
            if (listedAny)
            {
                runtime.append(", ");
            }
            listedAny = true;
        };
        const auto appendCoin = [&](std::uint32_t amount, std::size_t currency)
        {
            if (amount == 0)
            {
                return;
            }
            separator();
            runtime.append(std::to_string(amount) + " " +
                           std::string(proper_currency_name(static_cast<std::int32_t>(amount), currency, names)));
        };
        if (player->runic != 0)
        {
            // 00439902 prints the configured runic name (DAT_00482cdc, plural[4]) whatever the amount.
            separator();
            runtime.append(std::to_string(player->runic) + " " + names.plural[4]);
        }
        appendCoin(player->platinum, 3);
        appendCoin(player->gold, 2);
        appendCoin(player->silver, 1);
        appendCoin(player->copper, 0);

        for (const auto itemId : player->wornItems)
        {
            if (itemId == 0)
            {
                continue;
            }
            const auto *item = runtime.get_item_data(itemId);
            if (!item)
            {
                continue;
            }
            separator();
            const auto slot = item->equipRequirementAt398;
            const auto *location = slot < wearLocations.size() ? wearLocations[slot] : "Unknown";
            runtime.append(item->name);
            runtime.append(std::string(" (") + location + ")");
            for (auto &entry : grouped)
            {
                if (entry.id == itemId)
                {
                    --entry.count;
                }
            }
        }

        const auto readiedSlot = player->lightItemSlotAt6BA;
        if (readiedSlot >= 0 && readiedSlot < 100)
        {
            const auto itemId = player->inventoryItems[readiedSlot];
            for (auto &entry : grouped)
            {
                if (entry.id != itemId || entry.id == 0 || entry.count <= 0)
                {
                    continue;
                }
                const auto *item = runtime.get_item_data(itemId);
                if (!item)
                {
                    continue;
                }
                separator();
                runtime.append(item->name);
                runtime.append(" (Readied/" + std::to_string(player->inventoryUses[readiedSlot] / 10) + ")");
                --entry.count;
            }
        }

        if (player->weaponHand != 0)
        {
            for (auto &entry : grouped)
            {
                if (entry.id != player->weaponHand || entry.count <= 0)
                {
                    continue;
                }
                const auto *item = runtime.get_item_data(entry.id);
                if (!item)
                {
                    continue;
                }
                separator();
                const bool twoHanded = item->typeAt2F4 == 1 && (item->weaponType == 1 || item->weaponType == 3);
                runtime.append(item->name);
                runtime.append(twoHanded ? " (Two handed)" : " (Weapon Hand)");
                --entry.count;
            }
        }

        for (const auto &entry : grouped)
        {
            if (entry.id == 0 || entry.count <= 0)
            {
                continue;
            }
            const auto *item = runtime.get_item_data(entry.id);
            if (!item)
            {
                continue;
            }
            separator();
            if (entry.count > 1)
            {
                runtime.append(std::to_string(entry.count) + " ");
            }
            runtime.append(item->name);
        }
        runtime.append(listedAny ? "\r" : "Nothing!\r");

        runtime.displayUsersKeys(playerUser);
        const auto wealth = runtime.userCurrency(playerUser, rates);
        // 00439dcd: the line's last %s is the currency-table entry pushed before get_user_currency, the plural copper
        // name (00480248).
        runtime.append(std::string(green) + "Wealth: " + cyan + std::to_string(wealth) + " " + names.plural[0] + "\r");

        const auto percent = runtime.encumbrancePercent(*player);
        const char *burden = "None";
        const char *burdenColour = "\x1b[[\x1b[37m| \b \b \b]";
        if (percent >= 67)
        {
            burden = "Heavy";
            burdenColour = "\x1b[[\x1b[31m| \b \b \b]";
        }
        else if (percent >= 34)
        {
            burden = "Medium";
            burdenColour = "\x1b[[\x1b[33m| \b \b \b]";
        }
        else if (percent >= 17)
        {
            burden = "Light";
            burdenColour = "\x1b[[\x1b[32m| \b \b \b]";
        }
        // 00439e3f..00439e59 evaluate the maximum before the coin weight; the maximum prints through %d.
        const auto maximumWeight = static_cast<std::int32_t>(runtime.maxWeight(*player));
        const auto carriedWeight = static_cast<std::uint32_t>(runtime.coinWeight(*player) + player->carriedItemWeight);
        runtime.append(std::string(green) + "Encumbrance: " + cyan + std::to_string(carriedWeight) + "/" +
                       std::to_string(maximumWeight) + " - " + burdenColour + burden + " [" + std::to_string(percent) +
                       "%]" + "\x1b[[\x1b[0m| \b \b \b]" + "\r");
        runtime.tell_user(outputUser);
        runtime.setTerminalWidth(outputUser, 0);
    }

    void InventoryDisplayRuntime::displayUsersKeys(int user)
    {
        display_users_keys(user, *this, *this, *this);
    }

    std::uint32_t InventoryDisplayRuntime::userCurrency(int user, CurrencyRates rates)
    {
        return get_user_currency(user, *this, rates);
    }

    std::int32_t InventoryDisplayRuntime::encumbrancePercent(PlayerRecord &player)
    {
        return get_encumbrance_percent(-1, &player, *this, *this);
    }

    std::uint32_t InventoryDisplayRuntime::maxWeight(PlayerRecord &player)
    {
        return get_max_weight(-1, &player, *this, *this);
    }

    std::uint32_t InventoryDisplayRuntime::coinWeight(PlayerRecord &player)
    {
        return get_coin_weight(-1, &player, *this);
    }

} // namespace wccmmud
