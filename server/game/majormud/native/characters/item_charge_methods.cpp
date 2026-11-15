#include "item_charge_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto redHeader = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                   "\x1b[[\x1b[0;36m| \b \b \b \b]";

        void display_consumed_item(int user, const PlayerRecord &player, const ItemRecord &item, MessageCache &messages,
                                   ItemChargeRuntime &runtime)
        {
            if (item.destructionMessageAt418 == 0)
            {
                // One native prf.
                runtime.append(std::string("It's uses gone, ") + item.name + " disappears from your inventory!\r");
                runtime.tell_user(user);
                return;
            }
            const auto *message = messages.get_message_data(item.destructionMessageAt418);
            if (!message)
            {
                return;
            }
            runtime.appendItemFormat(message_line(*message, 1), item.name);
            runtime.append("\r");
            runtime.tell_user(user);
            if (message->line2[0] != '\0')
            {
                runtime.appendPlayerItemFormat(message_line(*message, 2), player.name, item.name);
                runtime.append("\r");
                runtime.tell_room(player.mapNumber, player.roomNumber, user, -1, 0, 1, 1, 0xff);
            }
        }

        void remove_worn_copies(int user, PlayerRecord &player, const ItemRecord &item)
        {
            for (auto &worn : player.wornItems)
            {
                if (worn != item.number)
                {
                    continue;
                }
                unequip_apply_item_abilities(user, &player, &item);
                worn = 0;
            }
        }

    } // namespace

    // 0041b4d2.
    bool deduct_item_charge(int user, ItemRecord *item, std::int32_t &uses, ItemRecords &items, MessageCache &messages,
                            RecordDatabase &database, ItemChargeRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        if (!player || !item)
        {
            return true;
        }
        if (uses == -1)
        {
            return false;
        }

        for (std::size_t slot = 0; slot < 100; ++slot)
        {
            if (player->inventoryItems[slot] != item->number || player->inventoryUses[slot] != uses)
            {
                continue;
            }
            player->inventoryUses[slot] =
                static_cast<std::int16_t>(static_cast<std::uint16_t>(player->inventoryUses[slot]) - 1u);
            uses = player->inventoryUses[slot];
            if (uses != 0 || item->retainAfterUsesAt42A != 0)
            {
                return false;
            }

            player->carriedItemWeight = static_cast<std::uint16_t>(player->carriedItemWeight - item->weightAt2F2);
            player->inventoryItems[slot] = 0;
            if (player->weaponHand == item->number)
            {
                unequip_apply_item_abilities(user, player, item);
                player->weaponHand = 0;
            }
            remove_worn_copies(user, *player, *item);
            if (player->lightItemSlotAt6BA == static_cast<std::int8_t>(slot))
            {
                player->lightItemSlotAt6BA = -1;
                const auto light = get_item_ability_value(0x36, 0, item, items);
                player->lightAtCC = static_cast<std::int16_t>(player->lightAtCC - light);
            }
            runtime.removeLogicalFromUser(item, player->bbsName, database);
            display_consumed_item(user, *player, *item, messages, runtime);
            return true;
        }

        for (std::size_t slot = 0; slot < 50; ++slot)
        {
            if (player->keyItems[slot] != item->number || player->keyUses[slot] != uses)
            {
                continue;
            }
            player->keyUses[slot] = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->keyUses[slot]) - 1u);
            uses = player->keyUses[slot];
            if (uses != 0 || item->retainAfterUsesAt42A != 0)
            {
                return false;
            }

            player->carriedItemWeight = static_cast<std::uint16_t>(player->carriedItemWeight - item->weightAt2F2);
            player->keyItems[slot] = 0;
            remove_worn_copies(user, *player, *item);
            runtime.removeLogicalFromUser(item, player->bbsName, database);
            display_consumed_item(user, *player, *item, messages, runtime);
            return true;
        }
        return true;
    }

    // 0043fdcc.
    bool consume_spell_material_component(PlayerRecord &player, int user, const SpellRecord &spell,
                                          std::uint32_t requiredItem, ItemRecords &items, MessageCache &messages,
                                          RecordDatabase &database, SpellComponentRuntime &runtime)
    {
        return consume_spell_material_component(
            player, user, spell, requiredItem, items, runtime,
            [&](int target, ItemRecord *item, std::int32_t &uses)
            { deduct_item_charge(target, item, uses, items, messages, database, runtime); });
    }

    bool consume_spell_material_component(PlayerRecord &player, int user, const SpellRecord &spell,
                                          std::uint32_t requiredItem, ItemRecords &items,
                                          SpellComponentRuntime &runtime, const MaterialChargeDeduction &deductCharge)
    {
        for (std::size_t slot = 0; slot < 100; ++slot)
        {
            if (player.inventoryItems[slot] != requiredItem)
            {
                continue;
            }
            auto *item = const_cast<ItemRecord *>(items.get_item_data(player.inventoryItems[slot]));
            if (!item)
            {
                player.inventoryItems[slot] = 0;
                player.inventoryUses[slot] = -2;
                continue;
            }
            std::int32_t uses = player.inventoryUses[slot];
            if (uses == 0)
            {
                continue;
            }
            deductCharge(user, item, uses);
            return true;
        }

        player.energyAtBA = static_cast<std::uint16_t>(player.energyAtBA - spell.energyAtBC);
        const auto mana = spell.manaAtF0 > 0 ? spell.manaAtF0 : 0;
        player.currentMana = static_cast<std::int16_t>(player.currentMana - mana);
        runtime.append(redHeader);
        runtime.append("You do not have the required material component to cast this spell!\r");
        runtime.prfPrompt(user);
        runtime.tell_user(user);
        runtime.append(redHeader);
        runtime.append(std::string(player.name) + " attempted to cast " + spell.name + ", but failed.\r");
        runtime.tell_room(player.mapNumber, player.roomNumber, user, -1, 10, 1, 1, 0xff);
        return false;
    }

} // namespace wccmmud
