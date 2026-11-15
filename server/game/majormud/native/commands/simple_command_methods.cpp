#include "simple_command_methods.hpp"
#include "direction_aliases.hpp"

#include "economy_methods.hpp"
#include "player_methods.hpp"
#include "support_methods.hpp"
#include "utility_methods.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto disarmBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                         "\x1b[[\x1b[1;31m| \b \b \b \b]";
        constexpr auto disarmBrightYellow = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                            "\x1b[[\x1b[1;33m| \b \b \b \b]";
        constexpr auto disarmGreen = "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr auto disarmClearGreen = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                          "\x1b[[\x1b[0;32m| \b \b \b \b]";

        std::string formatSplitExperience(std::uint32_t billions, std::uint32_t remainder)
        {
            if (billions == 0)
            {
                return std::to_string(remainder);
            }
            char text[32]{};
            std::snprintf(text, sizeof text, "%u%09u", billions, remainder);
            return text;
        }

        // The imported _atol as the commands see it: leading white space, one optional sign, then decimal digits
        // accumulated in a DWORD that wraps instead of clamping.
        std::int32_t wrappingAtol(const char *text)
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
            return bits <= 0x7fffffffu ? static_cast<std::int32_t>(bits)
                                       : -1 - static_cast<std::int32_t>(0xffffffffu - bits);
        }

        struct ConversationTarget
        {
                std::uint32_t number = 0;
                std::int32_t type = 0;
        };

        ConversationTarget find_conversation_target(PlayerRecord &player, MultipleOptions &options,
                                                    MonsterConversationRuntime &runtime)
        {
            runtime.rstrin();
            ConversationTarget target{};
            std::uint32_t auxiliary = 0;
            std::int32_t ordinal = 0;
            target.number = runtime.findActionTarget(player.roomNumber, player.mapNumber, runtime.argument(1),
                                                     target.type, auxiliary, ordinal, 1);
            terminate_multiple_matches((target.type & 0x20) != 0 ? 0 : 1, options, runtime);
            return target;
        }

        bool consume_inventory_item(PlayerRecord *player, std::int32_t context, std::uint16_t requiredType,
                                    std::uint32_t finderFlags, ItemRecords &items, MultipleOptions &options,
                                    ConsumableCommandRuntime &runtime)
        {
            if (!player)
            {
                return false;
            }
            player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
            player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
            if (runtime.argumentCount() == 1)
            {
                return false;
            }

            runtime.rstrin();
            std::int32_t uses = 0;
            std::int32_t matchedWords = 0;
            std::uint8_t slot = 0;
            std::int32_t matchCount = 0;
            auto *item = runtime.findItemInInventory(runtime.currentUser(), runtime.argument(1), uses, matchedWords,
                                                     slot, matchCount, finderFlags);
            if (matchCount > 1)
            {
                terminate_multiple_matches(0, options, runtime);
                return true;
            }
            terminate_multiple_matches(1, options, runtime);
            if (!item || !runtime.userCanUse(*player, *item))
            {
                return false;
            }

            const auto itemNumber = item->number;
            item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
            if (item->typeAt2F4 != requiredType)
            {
                return false;
            }
            if (uses == 0)
            {
                if (requiredType == 5)
                {
                    runtime.append("There is nothing more that ");
                    runtime.append(item->name);
                    runtime.append(" can do for you.\r");
                    runtime.tell_user(runtime.currentUser());
                    return true;
                }
                return false;
            }

            runtime.append(requiredType == 4 ? "You eat the " : "You drink the ");
            runtime.append(item->name);
            runtime.append(".\r");
            runtime.tell_user(runtime.currentUser());
            runtime.clrprf();
            if (player->movementBlockAt5F6 == 0)
            {
                runtime.append(player->name);
                runtime.append(requiredType == 4 ? " eats " : " drinks ");
                runtime.append(item->name);
                runtime.append(".\r");
                runtime.tell_room(player->mapNumber, player->roomNumber, runtime.currentUser(), -1, 0, 1, 1, 0xff);
                runtime.clrprf();
            }

            const bool applied = runtime.useNoTarget(*item, runtime.currentUser(), context);
            item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
            if (applied)
            {
                runtime.deductItemCharge(runtime.currentUser(), item, uses);
            }
            else if (requiredType == 4)
            {
                player->spellCounterAtCE =
                    static_cast<std::int16_t>(static_cast<std::uint16_t>(player->spellCounterAtCE) + 1u);
            }
            else
            {
                player->spellCounterAtD0 =
                    static_cast<std::int16_t>(static_cast<std::uint16_t>(player->spellCounterAtD0) + 1u);
            }
            return true;
        }

        // One native prf: "<lead>%s.\r" with the direction name.
        void appendDisarmResult(std::string_view lead, std::string_view direction, DisarmCommandRuntime &runtime)
        {
            runtime.append(std::string(lead) + std::string(direction) + ".\r");
        }

        void sendDisarmFailure(std::string_view direction, DisarmCommandRuntime &runtime)
        {
            runtime.append(disarmBrightRed);
            appendDisarmResult("You failed to disarm any trap to the ", direction, runtime);
            runtime.tell_user(runtime.currentUser());
        }

        void appendDisarmMessage(const MessageRecord &message, const PlayerRecord &player, const RoomRecord &room,
                                 std::size_t direction, DisarmCommandRuntime &runtime)
        {
            std::string formattedName(disarmGreen);
            formattedName.append(player.name);

            runtime.append(disarmBrightYellow);
            runtime.appendNameFormat(message_line(message, 2), formattedName.c_str());
            runtime.append("\r");
            runtime.tell_room(player.mapNumber, player.roomNumber, runtime.currentUser(), -1, 0, 1, 1, 0xff);

            runtime.append(disarmBrightYellow);
            runtime.appendNameFormat(message_line(message, 3), formattedName.c_str());
            runtime.append("\r");
            runtime.tell_room(player.mapNumber, room.exitRooms[direction], runtime.currentUser(), -1, 0, 1, 1, 0xff);

            runtime.append(disarmClearGreen);
            runtime.append(std::string(message_line(message, 1)) + "\r"); // one native prf("%s\r")
            runtime.tell_user(runtime.currentUser());
        }

        void markTrapDisarmed(RoomRecord &room, std::size_t direction)
        {
            room.dirty = 1;
            room.exitStates[direction] = room.exitStates[direction] == 0 ? 1 : 4;
        }

    } // namespace

    // 0045391f.
    bool cmd_list(PlayerRecord *player, RoomRecords &rooms, ShopListRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        if (runtime.argumentCount() != 1)
        {
            return false;
        }

        const auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        if (room && room->roomType == 1)
        {
            runtime.displayShopItems(room->shopIdAt440, runtime.currentUser());
        }
        else
        {
            runtime.append(brightRed);
            runtime.append("You cannot LIST if you are not in a shop!\r");
            runtime.tell_user(runtime.currentUser());
        }
        return true;
    }

    // 00458306.
    bool cmd_ask(PlayerRecord *player, MultipleOptions &options, MonsterConversationRuntime &runtime)
    {
        if (!player || runtime.argumentCount() < 2)
        {
            return false;
        }
        const auto target = find_conversation_target(*player, options, runtime);
        if ((target.type & 0x20) != 0)
        {
            return true;
        }
        if (target.type != 2)
        {
            return false;
        }

        runtime.rstrin();
        runtime.askMonsterAQuestion(target.number, runtime.argumentCount() == 2 ? nullptr : runtime.argument(2));
        return true;
    }

    // 004583cd.
    bool cmd_greet(PlayerRecord *player, MultipleOptions &options, MonsterConversationRuntime &runtime)
    {
        if (!player || runtime.argumentCount() < 2)
        {
            return false;
        }
        const auto target = find_conversation_target(*player, options, runtime);
        if ((target.type & 0x20) != 0)
        {
            return true;
        }
        if (target.type != 2)
        {
            return false;
        }
        runtime.askMonsterAQuestion(target.number, nullptr);
        return true;
    }

    // 00458154. AID marks a nonpositive-health target for the later recovery
    // update; it does not directly change hit points in this command.
    bool cmd_aid(PlayerRecord *player, PlayerRecords &players, MultipleOptions &options, AidCommandRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        const auto syntax = [&]
        {
            runtime.append(brightRed);
            runtime.append("Syntax: AID {user name}\r");
            runtime.tell_user(runtime.currentUser());
        };
        if (runtime.argumentCount() == 1)
        {
            syntax();
            return true;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        runtime.rstrin();
        std::int32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        std::int32_t ordinal = 0;
        const auto targetUser = runtime.findActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1),
                                                         targetType, auxiliary, ordinal, 0x82);
        if ((targetType & 0x20) != 0)
        {
            terminate_multiple_matches(0, options, runtime);
            return true;
        }
        terminate_multiple_matches(1, options, runtime);
        if (targetType != 1)
        {
            syntax();
            return true;
        }

        auto *target = players.get_player(static_cast<int>(targetUser));
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        if (!target || target->healthAtB0 > 0)
        {
            runtime.append(clearLine);
            runtime.append(target ? target->name : runtime.argument(1));
            runtime.append(" is in no need of assistance.\r");
            runtime.tell_user(runtime.currentUser());
            return true;
        }

        target->aidRecoveryAt6A8 = 1;
        runtime.append(clearLine);
        runtime.append("You have aided ");
        runtime.append(target->name);
        runtime.append(", ");
        runtime.append(possessive_pronoun(static_cast<int>(targetUser), players));
        runtime.append(" wounds are now healing.\r");
        runtime.tell_user(runtime.currentUser());

        runtime.append(clearLine);
        runtime.append(player->name);
        runtime.append(" has aided you.\r");
        runtime.prfPrompt(static_cast<int>(targetUser));
        runtime.tell_user(static_cast<int>(targetUser));
        return true;
    }

    // 004673c3.
    bool cmd_eat(PlayerRecord *player, std::int32_t context, ItemRecords &items, MultipleOptions &options,
                 ConsumableCommandRuntime &runtime)
    {
        return consume_inventory_item(player, context, 4, 0x104, items, options, runtime);
    }

    // 00467574.
    bool cmd_drink(PlayerRecord *player, std::int32_t context, ItemRecords &items, MultipleOptions &options,
                   ConsumableCommandRuntime &runtime)
    {
        return consume_inventory_item(player, context, 5, 0x204, items, options, runtime);
    }

    // 004528fb. The native argument-count branches both pass a null item, so ROB
    // currently selects only a player or monster even when extra words are given.
    bool cmd_rob(PlayerRecord *player, PlayerRecords &players, MultipleOptions &options, RobCommandRuntime &runtime)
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
            runtime.append("Syntax: ROB {user/monster}\r"); // 00488f1e
            runtime.tell_user(user);
            return true;
        }

        runtime.rstrin();
        std::int32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        std::int32_t ordinal = 0;
        const auto target = runtime.findActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1),
                                                     targetType, auxiliary, ordinal, 0x83);
        if ((targetType & 0x20) != 0)
        {
            terminate_multiple_matches(0, options, runtime);
            return true;
        }
        terminate_multiple_matches(1, options, runtime);
        constexpr auto clearBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                        "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        switch (targetType)
        {
        case 1:
        {
            player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
            player->movementBlockAt5F6 = 0;
            const auto *victim = players.get_player(static_cast<int>(target));
            if (!victim)
            {
                break;
            }
            if (victim->movementBlockAt5F6 == 0 || (player->flagsAt6F4 & 0x2000u) != 0)
            {
                runtime.addDelay(user, 1);
                runtime.robUser(static_cast<int>(target), nullptr, options);
            }
            else
            {
                runtime.append(clearBrightRed);
                runtime.append("You don't see that anywhere!\r"); // 00488f69
                runtime.tell_user(user);
            }
            break;
        }
        case 2:
            player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
            player->movementBlockAt5F6 = 0;
            runtime.addDelay(user, 1);
            runtime.robMonster(target, 0);
            break;
        case 4:
        case 8:
        case 0x10:
            runtime.append(clearBrightRed);
            runtime.append("Why would you want to rob from that?\r");
            runtime.tell_user(user);
            break;
        default:
            runtime.append(clearBrightRed);
            runtime.append("You don't see that anywhere!\r"); // 00488f69
            runtime.tell_user(user);
            break;
        }
        return true;
    }

    std::int32_t MarkupCommandRuntime::atol(const char *text)
    {
        return wrappingAtol(text);
    }

    // 00453715. Ability 184 on any inventory item must equal the room's gang-shop
    // key value. The requested percentage is clamped to the unsigned range 0..1000;
    // the original parses margv[1] again for each test it reaches.
    bool cmd_markup(PlayerRecord *player, RoomRecords &rooms, ShopRecords &shops, ItemRecords &items,
                    MarkupCommandRuntime &runtime)
    {
        if (!player)
        {
            return false;
        }
        const int user = runtime.currentUser();
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        if (runtime.argumentCount() < 2)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: MARKUP {percentage value}\r");
            runtime.tell_user(user);
            return true;
        }

        auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->roomType != 1)
        {
            runtime.append(brightRed);
            runtime.append("You cannot MARKUP if you are not in your gangs shop!\r");
            runtime.tell_user(user);
            return true;
        }
        auto *shop = shops.get_shop_data(room->shopIdAt440);
        constexpr auto clearWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        if (!shop || shop->typeAtCC != 11)
        {
            runtime.append(clearWhite);
            runtime.append("This is not a gang owned shop.\r");
            runtime.tell_user(user);
            return true;
        }

        bool hasKey = false;
        for (const auto itemId : player->inventoryItems)
        {
            if (get_item_ability_value(0xb8, itemId, nullptr, items) == room->gangShopKeyAbilityValueAt46E)
            {
                hasKey = true;
            }
        }
        if (!hasKey)
        {
            runtime.append(clearWhite);
            runtime.append("You do not have the correct item to set the markup value for this shop.\r");
            runtime.tell_user(user);
            return true;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        runtime.rstrin();
        const char *text = runtime.argument(1);
        std::uint16_t percent = 0;
        if (runtime.atol(text) >= 0)
        {
            percent = 1000;
            if (runtime.atol(text) < 1000)
            {
                percent = static_cast<std::uint16_t>(runtime.atol(text));
            }
        }
        shop->markupPercentAtD2 = percent;
        shop->dirtyAt1DC = 1;
        runtime.append(clearWhite);
        runtime.append("New gang shop markup value set to " + std::to_string(shop->markupPercentAtD2) + " percent.\r");
        runtime.tell_user(user);
        return true;
    }

    // 00454641. The maximum passed to calculate_stealth_chance is 95. Ability
    // 186 is perfect stealth and bypasses both random rolls.
    std::uint32_t cmd_sneak(PlayerRecord *player, AutocombatState &autocombat, MonsterThreats &monsters,
                            SneakCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        std::uint32_t result = 1;
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        if (!can_sneak(user, autocombat, runtime, runtime, monsters))
        {
            runtime.append("You may not sneak right now!\r");
            runtime.tell_user(user);
            runtime.addDelay(user, 1);
            return 1;
        }
        if (runtime.argumentCount() == 2)
        {
            return 0;
        }

        if (runtime.argumentCount() == 1)
        {
            if (is_inside_autocombat(user, autocombat))
            {
                runtime.displayAutocombatBroken(user, false);
            }
            runtime.killAutocombat(user, true);
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
            if (delay_done(user, runtime))
            {
                result = 2;
                runtime.addDelay(user, 1);
                runtime.append("Attempting to sneak...");
                const bool perfect = runtime.userHasAbility(0xba, -1, player);
                bool hidden = perfect;
                if (!hidden)
                {
                    const auto chance = calculate_stealth_chance(*player, 95, user, runtime, runtime, runtime);
                    hidden = runtime.genrdn(0, 100) < chance;
                }
                if (hidden)
                {
                    player->flagsAt6F4 |= 0x0004u;
                    runtime.append("\r");
                }
                else if (runtime.genrdn(0, 100) < static_cast<std::int16_t>(player->perception))
                {
                    runtime.append("You don't think you're sneaking.\r");
                }
                else
                {
                    runtime.append("\r");
                }
                runtime.tell_user(user);
            }
            else
            {
                runtime.append("You must wait before you may do that!\r");
                runtime.tell_user(user);
            }
        }
        else
        {
            runtime.append(brightRed);
            runtime.append("Syntax: SNEAK\r");
            runtime.tell_user(user);
        }

        if (runtime.diagnosticsEnabled(user) && runtime.userHasAbility(0xba, -1, player) &&
            (player->flagsAt6F4 & 0x0004u) != 0)
        {
            runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
            runtime.append("PERFECT STEALTH\r");
            runtime.tell_user(user);
        }
        return result;
    }

    // 0046713b. A player may have only one active type-six inventory light. The
    // selected slot, rather than just the item number, identifies that light.
    bool cmd_light(PlayerRecord *player, std::int32_t context, ItemRecords &items, MultipleOptions &options,
                   LightCommandRuntime &runtime)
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
            std::string_view description;
            const auto light = get_light_level(user, nullptr, description, runtime, runtime, runtime, runtime);
            runtime.append("The current light level is ");
            runtime.append(description);
            runtime.append("\r");
            if (runtime.diagnosticsEnabled(user))
            {
                runtime.append("Debug Light value: ");
                runtime.append(std::to_string(light));
                runtime.append("\r");
            }
            runtime.tell_user(user);
            return true;
        }

        runtime.rstrin();
        std::int32_t uses = 0;
        std::int32_t matchedWords = 0;
        std::uint8_t inventorySlot = 0;
        std::int32_t matchCount = 0;
        auto *item = runtime.findLightableInventoryItem(user, runtime.argument(1), uses, matchedWords, inventorySlot,
                                                        matchCount, 0x404);
        if (matchCount >= 2)
        {
            terminate_multiple_matches(0, options, runtime);
            return true;
        }
        terminate_multiple_matches(1, options, runtime);
        if (!item || uses == 0)
        {
            if (item && uses == 0 && item->typeAt2F4 == 6)
            {
                runtime.append("You must recharge that before you may light it again.\r");
                runtime.tell_user(user);
                return true;
            }
            return false;
        }

        const auto itemNumber = item->number;
        if (!runtime.userCanUse(*player, *item))
        {
            runtime.append("You may not light that item!\r");
            runtime.tell_user(user);
            return true;
        }
        item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
        if (item->typeAt2F4 != 6)
        {
            runtime.append(brightRed);
            runtime.append("You cannot light ");
            runtime.append(item->name);
            runtime.append("!\r");
            runtime.tell_user(user);
            return true;
        }
        if (player->lightItemSlotAt6BA != -1)
        {
            runtime.append("You already have something lit!\r");
            runtime.tell_user(user);
            return true;
        }

        runtime.clrprf();
        const bool used = runtime.useNoTarget(*item, user, context);
        item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
        if (!used)
        {
            return true;
        }
        player->lightItemSlotAt6BA = static_cast<std::int8_t>(inventorySlot);
        runtime.append("You lit the ");
        runtime.append(item->name);
        runtime.append(".\r");
        runtime.tell_user(user);
        runtime.append(player->name);
        runtime.append(" lights ");
        runtime.append(possessive_pronoun(user, runtime));
        runtime.append(" ");
        runtime.append(item->name);
        runtime.append(".\r");
        runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
        return true;
    }

    // 00457c57. The map filename is the room's thirteen-byte AnsiMap field. Every
    // fgets chunk is sent independently, up to the native 500-read guard.
    bool cmd_map(PlayerRecord *player, RoomRecords &rooms, MapCommandOutput &output)
    {
        if (!player)
        {
            return false;
        }
        const auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->ansiMapFileAt32B[0] == '\0')
        {
            output.append(brightRed);
            output.append("There is no map available for this room.\r");
            output.tell_user(output.currentUser());
            return true;
        }

        const auto *end = std::find(room->ansiMapFileAt32B, room->ansiMapFileAt32B + 13, '\0');
        const std::string path(room->ansiMapFileAt32B, end);
        std::unique_ptr<std::FILE, decltype(&std::fclose)> file(std::fopen(path.c_str(), "rt"), &std::fclose);
        output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
        if (file)
        {
            char line[500]{};
            for (int reads = 0; reads < 500 && std::fgets(line, sizeof line, file.get()); ++reads)
            {
                output.appendMapFormat(line);
                output.tell_user(output.currentUser());
            }
        }
        output.append("\r");
        output.tell_user(output.currentUser());
        return true;
    }

    // 00457794. Exit types 7/11 keep their open/closed/locked state in the
    // parameter dword, while legacy type 2 keeps it in the exit-state word.
    std::uint32_t cmd_lock(PlayerRecord *player, LockCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        player->flagsAt6F4 &= 0xfbffu;
        player->flagsAt7C8 &= 0xfeffu;

        // Native strings: 0048a5bf, 004888d8 + 0048a603/0048a6e4, 00488d16/33/52,
        // 0048a61d/636/667/680, 0048893e + 0048a6b1.
        if (runtime.isInsideAutocombat(user) || runtime.isBeingAttacked(user) || player->sneakBlockAt6F0 >= 1 ||
            runtime.monsterCouldAttack(-1, *player))
        {
            runtime.append("You may not lock doors or gates while attacking or being attacked!\r");
            runtime.tell_user(user);
            return 1;
        }
        if (runtime.argumentCount() == 1)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: LOCK {Direction}\r");
            runtime.tell_user(user);
            return 1;
        }

        std::int32_t direction = 0;
        // The DLL tests only `direction < 10` (signed); parse_command never yields a
        // negative command code, so the extra negative guard is unreachable.
        if (runtime.parseCommand(direction, runtime.argument(1)) == 0 || direction < 0 || direction >= 10)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: LOCK {direction}\r");
            runtime.tell_user(user);
            return 1;
        }

        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room)
        {
            return 1;
        }
        static constexpr std::array<std::size_t, 10> opposite{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};
        const auto exit = static_cast<std::size_t>(direction);
        if (room->exitRooms[exit] == 0)
        {
            runtime.append(brightRed);
            if (exit == 8)
            {
                runtime.append("There are no exits upwards!\r");
            }
            else if (exit == 9)
            {
                runtime.append("There are no exits downwards!\r");
            }
            else
            {
                runtime.append(std::string("There are no exits to the ") + direction_name(exit) + "!\r");
            }
            runtime.tell_user(user);
            return 1;
        }

        player->flagsAt6F4 &= 0xfffbu;
        player->movementBlockAt5F6 = 0;
        runtime.addDelay(user, 1);

        const auto lockReciprocalParameter = [&](std::uint16_t type)
        {
            room->exitParameters[exit] = 2;
            room->dirty = 1;
            auto *adjacent = runtime.get_room_data(room->exitRooms[exit], room->mapNumber);
            const auto reverse = opposite[exit];
            if (adjacent && adjacent->exitRooms[reverse] == room->roomNumber && adjacent->exitTypes[reverse] == type)
            {
                adjacent->dirty = 1;
                adjacent->exitParameters[reverse] = 2;
            }
        };

        const auto type = room->exitTypes[exit];
        if ((type == 7 || type == 11) && static_cast<std::int16_t>(room->exitStates[exit]) < 1)
        {
            if (room->exitParameters[exit] != 1)
            {
                runtime.append(type == 7 ? "You must close the door before you may lock it.\r"
                                         : "You must close the gate before you may lock it.\r");
                runtime.tell_user(user);
                return 1;
            }
            lockReciprocalParameter(type);
            runtime.append(type == 7 ? "The door is now locked.\r" : "The gate is now locked.\r");
            runtime.tell_user(user);
            runtime.addDelay(user, 1);
            return 1;
        }

        if (type == 2)
        {
            if (room->exitStates[exit] != 1)
            {
                runtime.append("You must close the door before you may lock it.\r");
                runtime.tell_user(user);
                return 1;
            }
            room->exitStates[exit] = 2;
            room->dirty = 1;
            auto *adjacent = runtime.get_room_data(room->exitRooms[exit], room->mapNumber);
            const auto reverse = opposite[exit];
            if (adjacent && adjacent->exitRooms[reverse] == room->roomNumber && adjacent->exitTypes[reverse] == 2)
            {
                adjacent->dirty = 1;
                adjacent->exitStates[reverse] = 2;
            }
            runtime.append("The door is now locked.\r");
            runtime.tell_user(user);
            runtime.addDelay(user, 1);
            return 1;
        }

        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
        runtime.append("There is no benefit to locking in that direction.\r");
        runtime.tell_user(user);
        return 1;
    }

    // 00454856. Pick a legacy door lock or a modern door/gate parameter lock,
    // update its compatible reverse exit, and queue both sides for reset.
    std::uint32_t cmd_picklock(PlayerRecord *player, ExitUpdateQueue &updates, PicklockCommandRuntime &runtime)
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
            return 0;
        }

        if (runtime.isInsideAutocombat(user))
        {
            runtime.displayAutocombatBroken(user, false);
        }
        runtime.killAutocombat(user, true);

        const auto syntax = [&]
        {
            runtime.append(brightRed);
            runtime.append("Syntax: PICKLOCK {direction}\r");
            runtime.tell_user(user);
        };
        const auto failed = [&]
        {
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
            runtime.append("Your skill fails you this time.\r");
            runtime.tell_user(user);
        };

        std::int32_t parsedDirection = 0;
        if (runtime.parseCommand(parsedDirection, runtime.argument(1)) == 0 || parsedDirection < 0 ||
            parsedDirection >= 10)
        {
            syntax();
            return 1;
        }
        const auto direction = static_cast<std::size_t>(parsedDirection);
        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room)
        {
            return 1;
        }
        if (room->exitRooms[direction] == 0)
        {
            failed();
            return 1;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        runtime.addDelay(user, 2);

        static constexpr std::array<std::size_t, 10> opposite{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};
        const auto countdown = [](std::uint32_t value)
        {
            const auto signedValue = static_cast<std::int32_t>(value);
            return signedValue < 2 ? 1 : signedValue;
        };
        const auto updateReverse = [&](bool acceptLegacyDoor)
        {
            auto *adjacent = runtime.get_room_data(room->exitRooms[direction], room->mapNumber);
            const auto reverse = opposite[direction];
            if (!adjacent || adjacent->exitRooms[reverse] != room->roomNumber)
            {
                return;
            }

            const auto reverseType = adjacent->exitTypes[reverse];
            if (reverseType == 7 || reverseType == 11)
            {
                adjacent->dirty = 1;
                adjacent->exitParameters[reverse] = 1;
                add_exit_to_list(adjacent->roomNumber, adjacent->mapNumber, static_cast<std::uint32_t>(reverse),
                                 countdown(adjacent->exitVisibilityAt3B0[reverse]), updates, runtime);
            }
            else if (acceptLegacyDoor && reverseType == 2)
            {
                adjacent->dirty = 1;
                adjacent->exitStates[reverse] = 1;
                add_exit_to_list(adjacent->roomNumber, adjacent->mapNumber, static_cast<std::uint32_t>(reverse),
                                 countdown(adjacent->exitMessages[reverse]), updates, runtime);
            }
        };
        const auto successOutput = [&]
        {
            // One native prf per line: the room line (three formats) and the unlock line.
            const std::string object = room->exitTypes[direction] == 11 ? "gate" : "door";
            const std::string lead =
                "You see " + std::string(player->characterName.first) + " pick the lock on the " + object;
            if (direction == 8)
            {
                runtime.append(lead + " above you.\r");
            }
            else if (direction == 9)
            {
                runtime.append(lead + " below you.\r");
            }
            else
            {
                runtime.append(lead + " to the " + direction_name(direction) + ".\r");
            }
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
            runtime.append("You successfully unlocked the " + object + ".\r");
            runtime.tell_user(user);
        };

        const auto skill = static_cast<std::int16_t>(player->picklocks);
        const auto type = room->exitTypes[direction];
        if (type == 2)
        {
            const auto threshold =
                static_cast<std::int32_t>(room->exitVisibilityAt3B0[direction] + static_cast<std::uint32_t>(skill));
            if (skill < 1 || runtime.genrdn(0, 100) >= threshold)
            {
                runtime.addDelay(user, 2);
                failed();
                return 1;
            }

            room->dirty = 1;
            room->exitStates[direction] = 1;
            add_exit_to_list(room->roomNumber, room->mapNumber, static_cast<std::uint32_t>(direction),
                             countdown(room->exitMessages[direction]), updates, runtime);
            updateReverse(true);
            successOutput();
            return 1;
        }

        if (type != 7 && type != 11)
        {
            failed();
            return 1;
        }
        if (room->exitParameters[direction] != 2)
        {
            failed();
            return 1;
        }

        const auto threshold = static_cast<std::int16_t>(room->exitStates[direction]) + skill;
        if (skill < 1 || runtime.genrdn(0, 100) >= threshold)
        {
            runtime.addDelay(user, 2);
            if (room->picklockFailureSpellAt5FA != 0)
            {
                runtime.roomCastOnUser(user, room->picklockFailureSpellAt5FA);
            }
            else
            {
                failed();
            }
            return 1;
        }

        room->dirty = 1;
        room->exitParameters[direction] = 1;
        add_exit_to_list(room->roomNumber, room->mapNumber, static_cast<std::uint32_t>(direction),
                         countdown(room->exitVisibilityAt3B0[direction]), updates, runtime);
        updateReverse(false);
        successOutput();
        return 1;
    }

    // 00455a3a. Modern door/gate types store open/closed state in the parameter
    // dword; legacy type 2 stores it in the state word. Reciprocal exits are
    // updated only when they point back to this room with a compatible type.
    std::uint32_t cmd_close(PlayerRecord *player, CloseCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        player->flagsAt6F4 &= 0xfbffu;
        player->flagsAt7C8 &= 0xfeffu;

        if (runtime.isInsideAutocombat(user) || runtime.isBeingAttacked(user) || player->sneakBlockAt6F0 >= 1 ||
            runtime.monsterCouldAttack(-1, *player))
        {
            runtime.append("You may not close doors or gates while attacking or being attacked!\r");
            runtime.tell_user(user);
            return 1;
        }

        const auto syntax = [&]
        {
            runtime.append(brightRed);
            runtime.append("Syntax: CLOSE {Direction}\r");
            runtime.tell_user(user);
        };
        if (runtime.argumentCount() == 1)
        {
            syntax();
            return 1;
        }

        std::int32_t direction = 0;
        if (runtime.parseCommand(direction, runtime.argument(1)) == 0 || direction < 0 || direction >= 10)
        {
            syntax();
            return 1;
        }

        static constexpr std::array<std::size_t, 10> opposite{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};
        const auto exit = static_cast<std::size_t>(direction);
        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->exitRooms[exit] == 0)
        {
            runtime.append(brightRed);
            runtime.append("That is not a door or a gate!\r");
            runtime.tell_user(user);
            return 1;
        }

        player->flagsAt6F4 &= 0xfffbu;
        player->movementBlockAt5F6 = 0;
        const auto type = room->exitTypes[exit];
        // Every message is one native prf; the bright-red prefix is its own prf.
        const auto tellLocalRoom = [&](std::string_view object)
        {
            runtime.append("You see " + std::string(player->name) + " close the " + std::string(object) + " to the " +
                           direction_name(exit) + ".\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
        };
        const auto rejectNotOpen = [&](std::string_view object)
        {
            runtime.append(brightRed);
            runtime.append("That " + std::string(object) + " is not open. Closing it will do nothing!\r");
            runtime.tell_user(user);
        };

        if (type == 7 || type == 11)
        {
            const auto object = type == 7 ? std::string_view("door") : std::string_view("gate");
            if (room->exitParameters[exit] != 0)
            {
                rejectNotOpen(object);
                return 1;
            }
            room->dirty = 1;
            room->exitParameters[exit] = 1;
            runtime.addDelay(user, 1);

            auto *adjacent = runtime.get_room_data(room->exitRooms[exit], room->mapNumber);
            const auto reverse = opposite[exit];
            if (adjacent && adjacent->exitRooms[reverse] == room->roomNumber &&
                (adjacent->exitTypes[reverse] == 7 || adjacent->exitTypes[reverse] == 11))
            {
                adjacent->dirty = 1;
                adjacent->exitParameters[reverse] = 1;
                runtime.append("The " + std::string(object) + " to the " + direction_name(reverse) + " just closed.\r");
                runtime.tell_room(adjacent->mapNumber, adjacent->roomNumber, user, -1, 0, 1, 1, 0xff);
            }
            tellLocalRoom(object);
            runtime.append("The " + std::string(object) + " is now closed.\r");
            runtime.tell_user(user);
            return 1;
        }

        if (type == 2)
        {
            if (room->exitStates[exit] != 0)
            {
                // The DLL tests type 7 here after already selecting type 2, so its
                // failure text calls this legacy door a gate.
                rejectNotOpen("gate");
                return 1;
            }
            room->dirty = 1;
            room->exitStates[exit] = 1;
            runtime.addDelay(user, 1);

            auto *adjacent = runtime.get_room_data(room->exitRooms[exit], room->mapNumber);
            const auto reverse = opposite[exit];
            if (adjacent && adjacent->exitRooms[reverse] == room->roomNumber && adjacent->exitTypes[reverse] == 2)
            {
                adjacent->dirty = 1;
                adjacent->exitStates[reverse] = 1;
                runtime.append("The door to the " + std::string(direction_name(reverse)) + " just closed.\r");
                runtime.tell_room(adjacent->mapNumber, adjacent->roomNumber, user, -1, 0, 1, 1, 0xff);
            }
            tellLocalRoom("door");
            runtime.append("The door is now closed.\r");
            runtime.tell_user(user);
            return 1;
        }

        runtime.append(brightRed);
        runtime.append("That is not a door or a gate!\r");
        runtime.tell_user(user);
        return 1;
    }

    // 00455166. OPEN first interprets its operand as a direction. If parsing does
    // not produce a direction it falls back to an inventory type-8 container and
    // awards independently randomized currency after a successful use action.
    std::uint32_t cmd_open(PlayerRecord *player, std::int32_t context, ItemRecords &items, MultipleOptions &options,
                           OpenCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        player->flagsAt6F4 &= 0xfbffu;
        player->flagsAt7C8 &= 0xfeffu;

        const auto syntax = [&]
        {
            runtime.append(brightRed);
            runtime.append("Syntax: OPEN {Direction|Item}\r");
            runtime.tell_user(user);
        };
        if (runtime.argumentCount() == 1)
        {
            syntax();
            return 1;
        }

        if (runtime.isInsideAutocombat(user))
        {
            runtime.displayAutocombatBroken(user, false);
        }
        runtime.killAutocombat(user, true);

        std::int32_t direction = 0;
        if (runtime.parseCommand(direction, runtime.argument(1)) == 0 || direction < 0 || direction >= 10)
        {
            runtime.rstrin();
            std::int32_t uses = 0;
            std::int32_t matchedWords = 0;
            std::uint8_t slot = 0;
            std::int32_t matchCount = 0;
            auto *found =
                runtime.findItemInInventory(user, runtime.argument(1), uses, matchedWords, slot, matchCount, 4);
            if (matchCount >= 2)
            {
                terminate_multiple_matches(0, options, runtime);
                return 1;
            }
            terminate_multiple_matches(1, options, runtime);
            if (!found)
            {
                syntax();
                return 1;
            }
            if (!runtime.userCanUse(*player, *found))
            {
                return 0;
            }

            const auto itemNumber = found->number;
            auto *item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
            if (!item || item->typeAt2F4 != 8)
            {
                return 0;
            }
            if (uses == 0)
            {
                runtime.append("There is nothing more that " + std::string(item->name) + " can do for you.\r");
                runtime.tell_user(user);
                return 1;
            }

            const bool used = runtime.useNoTarget(*item, user, context);
            item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
            if (!used || !item)
            {
                return 1;
            }
            const auto award = [&](std::uint32_t maximum, std::uint32_t &balance)
            {
                if (maximum != 0)
                {
                    balance += runtime.longRandom(0, maximum);
                }
            };
            award(item->openRunicAt3B0, player->runic);
            award(item->openPlatinumAt3B4, player->platinum);
            award(item->openGoldAt3B8, player->gold);
            award(item->openSilverAt3BC, player->silver);
            award(item->openCopperAt3C0, player->copper);
            runtime.deductItemCharge(user, *item, uses);
            return 1;
        }

        static constexpr std::array<std::size_t, 10> opposite{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};
        const auto exit = static_cast<std::size_t>(direction);
        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->exitRooms[exit] == 0)
        {
            runtime.append(brightRed);
            runtime.append("That is not a door or a gate!\r");
            runtime.tell_user(user);
            return 1;
        }

        player->flagsAt6F4 &= 0xfffbu;
        player->movementBlockAt5F6 = 0;
        const auto type = room->exitTypes[exit];
        const auto schedule = [&](RoomRecord &source, std::size_t sourceExit, bool legacy)
        {
            const auto configured = legacy ? source.exitMessages[sourceExit] : source.exitVisibilityAt3B0[sourceExit];
            // The DLL compares the configured countdown as a signed dword: one or less (including negative) becomes 1.
            runtime.addExitToList(source.roomNumber, source.mapNumber, static_cast<std::uint32_t>(sourceExit),
                                  static_cast<std::int32_t>(configured) <= 1 ? 1u : configured);
        };
        // Every message is one native prf.
        const auto tellLocalRoom = [&](std::string_view object)
        {
            runtime.append("You see " + std::string(player->name) + " open the " + std::string(object) + " to the " +
                           direction_name(exit) + ".\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
        };

        if (type == 7 || type == 11)
        {
            const auto object = type == 7 ? std::string_view("door") : std::string_view("gate");
            if (room->exitParameters[exit] == 0)
            {
                runtime.append("The " + std::string(object) + " was already open.\r");
                runtime.tell_user(user);
                return 1;
            }
            if (room->exitParameters[exit] != 1)
            {
                runtime.append("The " + std::string(object) + " is locked.\r");
                runtime.tell_user(user);
                return 1;
            }

            room->dirty = 1;
            room->exitParameters[exit] = 0;
            runtime.addDelay(user, 1);
            schedule(*room, exit, false);
            auto *adjacent = runtime.get_room_data(room->exitRooms[exit], room->mapNumber);
            const auto reverse = opposite[exit];
            if (adjacent && adjacent->exitRooms[reverse] == room->roomNumber &&
                (adjacent->exitTypes[reverse] == 7 || adjacent->exitTypes[reverse] == 11))
            {
                adjacent->dirty = 1;
                adjacent->exitParameters[reverse] = 0;
                schedule(*adjacent, reverse, false);
                runtime.append("The " + std::string(object) + " to the " + direction_name(reverse) + " just opened.\r");
                runtime.tell_room(adjacent->mapNumber, adjacent->roomNumber, user, -1, 0, 1, 1, 0xff);
            }
            tellLocalRoom(object);
            runtime.append("The " + std::string(object) + " is now open.\r");
            runtime.tell_user(user);
            return 1;
        }

        if (type == 2)
        {
            if (room->exitStates[exit] == 0)
            {
                runtime.append("The door was already open.\r");
                runtime.tell_user(user);
                return 1;
            }
            if (room->exitStates[exit] != 1)
            {
                runtime.append("The door is locked.\r");
                runtime.tell_user(user);
                return 1;
            }

            room->dirty = 1;
            room->exitStates[exit] = 0;
            runtime.addDelay(user, 1);
            schedule(*room, exit, true);
            auto *adjacent = runtime.get_room_data(room->exitRooms[exit], room->mapNumber);
            const auto reverse = opposite[exit];
            if (adjacent && adjacent->exitRooms[reverse] == room->roomNumber)
            {
                if (adjacent->exitTypes[reverse] == 7 || adjacent->exitTypes[reverse] == 11)
                {
                    adjacent->dirty = 1;
                    adjacent->exitParameters[reverse] = 0;
                    schedule(*adjacent, reverse, false);
                    // Native code chooses the label from the local type (2), so
                    // this mixed-format reverse exit is announced as a gate.
                    runtime.append("The gate to the " + std::string(direction_name(reverse)) + " just opened.\r");
                    runtime.tell_room(adjacent->mapNumber, adjacent->roomNumber, user, -1, 0, 1, 1, 0xff);
                }
                else if (adjacent->exitTypes[reverse] == 2)
                {
                    adjacent->dirty = 1;
                    adjacent->exitStates[reverse] = 0;
                    schedule(*adjacent, reverse, true);
                    runtime.append("The door to the " + std::string(direction_name(reverse)) + " just opened.\r");
                    runtime.tell_room(adjacent->mapNumber, adjacent->roomNumber, user, -1, 0, 1, 1, 0xff);
                }
            }
            tellLocalRoom("door");
            runtime.append("The door is now open.\r");
            runtime.tell_user(user);
            return 1;
        }

        runtime.append(brightRed);
        runtime.append("That is not a door or a gate!\r");
        runtime.tell_user(user);
        return 1;
    }

    // 00455fa4. DRAG without operands stops an active drag. With a player target,
    // a downed player may be attached immediately or queued for one direction.
    bool DragCommandRuntime::userBeingDragged(int user)
    {
        return user_being_dragged(user, *this, *this);
    }

    std::uint32_t cmd_drag(PlayerRecord *player, MultipleOptions &options, DragCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        player->flagsAt6F4 &= 0xfbffu;
        player->flagsAt7C8 &= 0xfeffu;

        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto clearBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        if (runtime.argumentCount() <= 1)
        {
            if (runtime.argumentCount() == 1 && (player->flagsAt6F4 & 0x0002u) != 0)
            {
                runtime.append(clearLine);
                const auto *dragged = runtime.get_player(player->draggedUser);
                runtime.append(std::string("You are no longer dragging ") +
                               (dragged ? dragged->name : "unknown player") + ".\r");
                runtime.tell_user(user);
                player->flagsAt6F4 &= 0xfffdu;
            }
            return 1;
        }

        runtime.rstrin();
        std::int32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        std::int32_t ordinal = 0;
        const auto targetUser = runtime.findActionTarget(player->roomNumber, player->mapNumber, runtime.argument(1),
                                                         targetType, auxiliary, ordinal, 0x82);
        if ((targetType & 0x20) != 0)
        {
            terminate_multiple_matches(0, options, runtime);
            return 1;
        }
        terminate_multiple_matches(1, options, runtime);
        if (targetType != 1)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: DRAG {user name} [{direction}]\r");
            runtime.tell_user(user);
            return 1;
        }

        player->flagsAt6F4 &= 0xfffbu;
        player->movementBlockAt5F6 = 0;
        if (static_cast<std::uint32_t>(user) == targetUser)
        {
            runtime.append(brightRed);
            runtime.append("Why would you want to drag yourself around?\r");
            runtime.tell_user(user);
            return 1;
        }

        // TODO: native behavior. The DLL reads the target record without a null test; the fallbacks below are
        // outside the verified contract.
        auto *target = runtime.get_player(static_cast<int>(targetUser));
        if (runtime.userBeingDragged(static_cast<int>(targetUser)))
        {
            runtime.append(clearBrightRed);
            runtime.append(std::string(target ? target->name : runtime.argument(1)) + " is already being dragged.\r");
            runtime.tell_user(user);
            return 1;
        }
        if (target && target->movementBlockAt5F6 != 0 && (player->flagsAt6F4 & 0x2000u) == 0)
        {
            runtime.append(clearBrightRed);
            runtime.append("Syntax: DRAG {user name} {direction} \r");
            runtime.tell_user(user);
            return 1;
        }

        if (!target || target->healthAtB0 > 0)
        {
            const char *targetName = target ? target->name : runtime.argument(1);
            runtime.append(clearLine);
            runtime.append(std::string(targetName) + " is too healthy to be dragged.\r");
            runtime.tell_user(user);
            if (target && target->visibilityLevelAt722 == 0)
            {
                runtime.append(clearLine);
                runtime.append(std::string(player->name) + " tried to drag you from the room.\r");
                runtime.prfPrompt(static_cast<int>(targetUser));
                runtime.tell_user(static_cast<int>(targetUser));
            }
            runtime.append(clearLine);
            runtime.append(std::string(player->name) + " attempted to drag " + targetName + " out of the room.\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, static_cast<int>(targetUser), 0x14, 1, 1,
                              0xff);
            return 1;
        }

        std::int32_t direction = 0;
        const bool hasDirection =
            runtime.argumentCount() >= 3 && runtime.parseCommand(direction, runtime.argument(2)) != 0;
        if (hasDirection && direction >= 10)
        {
            return 1;
        }
        // TODO: native behavior. A negative direction indexes before the exit table and a missing room is read
        // without a test; both return here instead.
        if (hasDirection && direction < 0)
        {
            return 1;
        }
        const auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room)
        {
            return 1;
        }
        if (room->roomType == 5 && runtime.arenaDragRestrictionEnabled())
        {
            runtime.append("You may not drag from the colliseum\r");
            runtime.tell_user(user);
            return 1;
        }
        if (!hasDirection)
        {
            player->flagsAt6F4 |= 0x0002u;
            player->draggedUser = static_cast<std::int16_t>(targetUser);
            runtime.append(std::string("You are now dragging ") + target->name + ".\r");
            runtime.tell_user(user);
            return 1;
        }

        const auto exit = static_cast<std::size_t>(direction);
        if (room->exitRooms[exit] == 0)
        {
            runtime.append(brightRed);
            if (exit == 8)
            {
                runtime.append("There are no exits upwards!\r");
            }
            else if (exit == 9)
            {
                runtime.append("There are no exits downwards!\r");
            }
            else
            {
                runtime.append(std::string("There are no exits to the ") + direction_name(exit) + "!\r");
            }
            runtime.tell_user(user);
            return 1;
        }

        player->flagsAt6F4 |= 0x0002u;
        player->draggedUser = static_cast<std::int16_t>(targetUser);
        if (delay_done(user, runtime))
        {
            runtime.addDelay(user, 1);
        }
        player->queuedExitAt6F6 = static_cast<std::int16_t>(direction);
        return 2;
    }

    // 0045ac32. SHARE defaults to party scope. A fifth argument beginning with
    // ROOM selects room scope; other fifth arguments retain the party default.
    std::uint32_t cmd_share(PlayerRecord *player, ShareCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);

        constexpr auto syntaxPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                      "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        const auto syntax = [&](bool includeDefault)
        {
            runtime.append(syntaxPrefix);
            runtime.append(includeDefault ? "Syntax: SHARE {amount} {currency} [WITH ROOM/PARTY] - default: PARTY\r"
                                          : "Syntax: SHARE {amount} {currency} [WITH ROOM/PARTY]\r");
            runtime.tell_user(runtime.currentUser());
        };

        if (runtime.argumentCount() < 3)
        {
            syntax(true);
            return 1;
        }
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        const auto amount = runtime.atol(runtime.argument(1));
        if (amount < 1)
        {
            syntax(false);
            return 1;
        }
        const auto currency = runtime.matchCurrency(runtime.argument(2));
        if (currency == -1)
        {
            syntax(false);
            return 1;
        }
        if (runtime.argumentCount() != 3 && runtime.sameto(runtime.argument(3), "with") == 0)
        {
            syntax(false);
            return 1;
        }
        const bool withRoom = runtime.argumentCount() > 4 && runtime.sameto(runtime.argument(4), "room") != 0;
        return runtime.shareCurrency(runtime.currentUser(), static_cast<std::uint32_t>(amount), currency, withRoom);
    }

    // 00454fc9. Return two means a valid no-argument or directional search was
    // started; visibility and combat failures are handled but retain return one.
    std::uint32_t cmd_search(PlayerRecord *player, PlayerRecords &players, RoomRecords &rooms, GameSessions &sessions,
                             UserAbilities &abilities, SearchCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const auto user = runtime.currentUser();
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;

        std::int32_t light = 0;
        std::string_view lightDescription;
        if (!can_see(user, player, &light, &lightDescription, players, rooms, sessions, abilities, runtime))
        {
            runtime.addDelay(user, 1);
            return 1;
        }
        if (runtime.isInsideAutocombat(user))
        {
            runtime.append("You may not search while attacking!\r");
            runtime.tell_user(user);
            runtime.addDelay(user, 1);
            return 1;
        }

        if (runtime.argumentCount() == 1)
        {
            runtime.displayItemsInRoom(user, 0, true, true);
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                           "\x1b[[\x1b[0;36m| \b \b \b \b]");
            runtime.append(std::string(player->name) + " is searching the area.\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
            runtime.addDelay(user, 1);
            return 2;
        }
        if (runtime.argumentCount() == 2)
        {
            std::int32_t direction = 0;
            if (runtime.parseCommand(direction, runtime.argument(1)) != 0 && direction < 10)
            {
                runtime.searchForHiddenExits(user, direction);
            }
            else
            {
                runtime.append("Why would you want to search that?\r");
                runtime.tell_user(user);
            }
            runtime.addDelay(user, 1);
            return 2;
        }
        return 0;
    }

    namespace
    {
        // The direction table at 0047FEBC contains literal backspaces for terminal
        // rendering. Keep those bytes when reporting searches and blocked movement.
        constexpr const char *kDirectionClearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr const char *kMoveSneakWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[0;37m| \b \b \b \b]";
        constexpr const char *kMoveWeightWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[1;37m| \b \b \b \b]";

        std::string searchNothingMessage(std::int32_t direction)
        {
            if (direction == 8)
            {
                return "You notice nothing different above you.\r";
            }
            if (direction == 9)
            {
                return "You notice nothing different below you.\r";
            }
            return "You notice nothing different to the " + std::string(direction_name(direction)) + ".\r";
        }

        std::string foundExitMessage(std::int32_t direction)
        {
            if (direction == 8)
            {
                return "You found an exit upwards!\r";
            }
            if (direction == 9)
            {
                return "You found an exit downwards!\r";
            }
            return "You found an exit to the " + std::string(direction_name(direction)) + "!\r";
        }

        std::string foundTrapMessage(std::int32_t direction)
        {
            if (direction == 8)
            {
                return "You found a trap above you!\r";
            }
            if (direction == 9)
            {
                return "You found a trap below you!\r";
            }
            return "You found a trap to the " + std::string(direction_name(direction)) + "!\r";
        }
    } // namespace

    // 00420597. The command parser supplies directions 0..9; an explicit range
    // guard replaces the DLL's unchecked indexing for direct callers.
    void search_for_hidden_exits(int user, std::int32_t direction, PlayerRecords &players, RoomRecords &rooms,
                                 ExitUpdateQueue &updates, HiddenExitSearchRuntime &runtime)
    {
        if (direction < 0 || direction >= 10)
        {
            return;
        }
        auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }
        auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        if (!room)
        {
            return;
        }

        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                       "\x1b[[\x1b[0;36m| \b \b \b \b]");
        runtime.append(std::string(player->name) + " is searching for exits.\r");
        runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);

        std::string response;
        if (room->exitTypes[direction] == 6)
        {
            if ((room->exitParameters[direction] & 0x02) == 0)
            {
                response = searchNothingMessage(direction);
            }
            else
            {
                const int perception = static_cast<std::int16_t>(player->perception);
                const int chance = std::max(perception - 15, 3);
                if (runtime.genrdn(0, 100) < chance)
                {
                    room->dirty = 1;
                    room->exitParameters[direction] = 4;
                    response = foundExitMessage(direction);
                    add_exit_to_list(room->roomNumber, room->mapNumber, static_cast<std::uint32_t>(direction), 1,
                                     updates, runtime);
                }
                else
                {
                    response = searchNothingMessage(direction);
                }
            }
        }
        else if (room->exitTypes[direction] == 9)
        {
            response = runtime.genrdn(0, 100) < static_cast<std::int16_t>(player->traps)
                           ? foundTrapMessage(direction)
                           : searchNothingMessage(direction);
        }
        else
        {
            response = searchNothingMessage(direction);
        }
        runtime.append(kDirectionClearLine);
        runtime.append(response);
        runtime.tell_user(user);
    }

    // 00456f54. TRAIN STATS enters the character editor only in an eligible
    // training shop and only while none of the six effective-stat abilities apply.
    std::uint32_t cmd_train(PlayerRecord *player, TrainCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        if (runtime.trainingBlocked())
        {
            runtime.append(disarmBrightRed);
            runtime.append("You may not do any training while in tournament mode!\r");
            runtime.tell_user(user);
            return 1;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400U);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100U);
        if (runtime.argumentCount() == 1)
        {
            runtime.trainLevel(user);
            return 1;
        }
        if (runtime.argumentCount() != 2 || runtime.sameas(runtime.argument(1), "stats") == 0)
        {
            return 0;
        }

        auto rejectLocation = [&]
        {
            runtime.append(disarmBrightRed);
            runtime.append("You may not train your stats here!\r");
            runtime.tell_user(user);
            return 1U;
        };
        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room || room->roomType != 1)
        {
            return rejectLocation();
        }

        for (std::uint32_t ability = 44; ability <= 49; ++ability)
        {
            if (runtime.playerHasAbility(ability, *player))
            {
                runtime.append(disarmBrightRed);
                runtime.append("Your stats are unnaturally altered!  You may not train stats now.\r");
                runtime.tell_user(user);
                return 1;
            }
        }

        auto *shop = runtime.get_shop_data(room->shopIdAt440);
        if (!shop || shop->typeAtCC != 8 ||
            (shop->trainingClassAtD6 != 0 && shop->trainingClassAtD6 != player->classId))
        {
            return rejectLocation();
        }

        runtime.savePlayer(user);
        if (!runtime.suppressDepartureAnnouncement(user))
        {
            runtime.announceDeparture(user, player->name);
        }
        runtime.leaveGameForEditor();
        runtime.editCharacterStats(false);
        return 2;
    }

    // 0041e6e8. The training fee is denominated in silver and uses the shop's
    // markup field. Character-point and byte additions retain native wrapping.
    bool train_level(int user, const CurrencyNames &currencyNames, LevelTrainingRuntime &runtime, CurrencyRates rates)
    {
        auto *player = runtime.get_player(user);
        if (!player)
        {
            return false;
        }
        const auto *playerClass = runtime.get_class_data(player->classId);
        const auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room)
        {
            return false;
        }
        if (room->roomType != 1)
        {
            runtime.append("You must be in an appropriate training room to train!\r");
            runtime.tell_user(user);
            return false;
        }
        const auto *shop = runtime.get_shop_data(room->shopIdAt440);
        if (!shop)
        {
            return false;
        }
        if (shop->typeAtCC != 8)
        {
            runtime.append("You must be in an appropriate training room to train!\r");
            runtime.tell_user(user);
            return false;
        }
        if (shop->trainingClassAtD6 != 0 && shop->trainingClassAtD6 != player->classId)
        {
            runtime.append("This shop is not suitable for your training.\r");
            runtime.tell_user(user);
            return false;
        }

        const bool kaiClass = playerClass && playerClass->magicType == 5;
        if (kaiClass)
        {
            runtime.updateKaiPowers(user);
        }
        const auto nextLevel = static_cast<std::uint32_t>(player->level) + 1u;
        if (nextLevel < shop->minimumTrainingLevelAtCE)
        {
            runtime.append("You have not progressed far enough to use the training provided here.\r");
            runtime.tell_user(user);
            return false;
        }
        if (nextLevel > shop->maximumTrainingLevelAtD0)
        {
            runtime.append("You have progressed too far to use the training provided here.\r");
            runtime.tell_user(user);
            return false;
        }
        if (player->level >= runtime.maximumTrainableLevel() && !runtime.hasTrainingOverrideKey())
        {
            runtime.append("You may not train any further.  Please contact your sysop\r");
            runtime.append("for appropriate access so that you may continue your training.\r");
            runtime.tell_user(user);
            return false;
        }

        const auto *race = runtime.get_race_data(player->raceId);
        if (!playerClass || !race)
        {
            return false;
        }
        // Native new_calc_exp_needed returns an alczer'd pair; this path does not
        // galfree it before the experience refusal (a native leak not modelled).
        const auto required =
            new_calc_exp_needed(player->level, playerClass->experienceModifierAt24 + race->experienceModifierAt62);
        constexpr auto diagnosticWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]"; // 0047e11b
        const auto diagnostic = [&](const char *text)
        {
            if (runtime.diagnosticsEnabled(user))
            {
                runtime.append(diagnosticWhite);
                runtime.append(text);
            }
        };
        bool enoughExperience = false;
        if (required.billions < player->experienceBillions)
        {
            enoughExperience = true;
            diagnostic("NEW EXP : Player has required. More billions\r");
        }
        else if (required.remainder <= player->experienceRemainder && required.billions == player->experienceBillions)
        {
            enoughExperience = true;
            diagnostic("NEW EXP : Player has required. More remainder\r");
        }
        else
        {
            diagnostic("NEW EXP : Player does NOT have required exp.\r");
        }
        if (!enoughExperience)
        {
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"); // 0047dcbc
            runtime.append("You do not have the required experience to train yet!\r");
            runtime.tell_user(user);
            return false;
        }

        const auto levelCost = static_cast<std::uint32_t>(player->level) * 5u;
        const auto silverCost =
            static_cast<std::uint32_t>((static_cast<std::uint64_t>(shop->markupPercentAtD2 + 100u) * levelCost) &
                                       0xffffffffu) /
            100u;
        Currency payment{};
        payment.silver = silverCost;
        if (!check_currency(user, payment, runtime, rates))
        {
            runtime.append("You do not have the money required for your training.\r");
            runtime.tell_user(user);
            return false;
        }

        const auto oldLives = player->livesRemaining;
        runtime.append("You hand over");
        deduct_currency(user, payment, true, runtime, runtime, currencyNames, rates);
        player->level = static_cast<std::uint16_t>(player->level + 1u);
        runtime.append(" and you receive training to attain level " + std::to_string(player->level) + ".\r");

        const auto updateTitle = [&]
        {
            const auto title = runtime.classTitle(player->classId, player->level, player->sex);
            std::snprintf(player->title, sizeof player->title, "%s", title.c_str());
        };
        updateTitle();
        runtime.append("You receive the following:\r");

        std::int32_t points = 0;
        if (player->level <= 10)
        {
            points = 10;
        }
        else if (player->level <= 20)
        {
            points = 15;
        }
        else
        {
            points = ((static_cast<std::int32_t>(player->level) - 1) / 10) * 5 + 10;
        }
        runtime.append(std::to_string(points) + " additional character points\r");
        player->characterPointsAt6E2 = static_cast<std::uint16_t>(player->characterPointsAt6E2 + points);
        player->characterPointsAt6FA = static_cast<std::uint16_t>(player->characterPointsAt6FA + points);

        const auto hitMaximum = std::max<std::int32_t>(0, static_cast<std::int16_t>(playerClass->maximumHitPoints) + 1);
        const auto hitRoll = static_cast<std::uint8_t>(runtime.genrdn(0, hitMaximum));
        if (hitRoll != 0)
        {
            player->hitPointBonusAt724 = static_cast<std::uint8_t>(player->hitPointBonusAt724 + hitRoll);
        }

        player->livesRemaining = static_cast<std::int16_t>(player->livesRemaining + runtime.livesPerLevel());
        if (player->livesRemaining > 9)
        {
            player->livesRemaining = 9;
        }
        if (player->livesRemaining != oldLives)
        {
            runtime.append(std::to_string(static_cast<std::int32_t>(player->livesRemaining) - oldLives) +
                           " additional lives\r");
        }

        runtime.calculateSecondaryStats(user, 2);
        updateTitle();
        if (kaiClass)
        {
            runtime.updateKaiPowers(user);
        }
        return true;
    }

    // 0045a7ca. The command displays the newer billions/remainder experience pair.
    // Its diagnostic-only legacy line and an otherwise unused preliminary
    // subtraction are retained because the latter mutates the needed pair on a
    // borrow and therefore changes the normal display.
    std::uint32_t cmd_experience(PlayerRecord *player, ExperienceCommandRuntime &runtime)
    {
        auto *unusedDifference = runtime.allocateExperiencePair();
        unusedDifference[0] = 0;
        unusedDifference[1] = 0;
        if (!player || runtime.argumentCount() >= 2)
        {
            return 0;
        }
        const auto *race = runtime.get_race_data(player->raceId);
        const auto *playerClass = runtime.get_class_data(player->classId);
        // TODO: native behavior on missing data enters output with incoming ESI;
        // this explicit return is outside the verified valid-record contract.
        if (!race || !playerClass)
        {
            return 1;
        }

        if ((player->flagsAt7D4 & 0x2000u) == 0)
        {
            restructure_experience(player);
        }
        auto *allocatedNeeded = runtime.allocateExperiencePair();
        auto needed =
            new_calc_exp_needed(player->level, static_cast<std::int32_t>(race->experienceModifierAt62) +
                                                   static_cast<std::int32_t>(playerClass->experienceModifierAt24));
        allocatedNeeded[0] = needed.billions;
        allocatedNeeded[1] = needed.remainder;

        const int user = runtime.currentUser();
        if (runtime.diagnosticsEnabled(user))
        {
            // Two prf lines; the current billions go through "%d".
            runtime.append("\rCMD EXP : NEXT LEVEL EXP : BILLIONS " + std::to_string(needed.billions) + " REMAINDER " +
                           std::to_string(needed.remainder) + "\r");
            runtime.append("CMD EXP : CURRENT EXP : BILLIONS " +
                           std::to_string(static_cast<std::int32_t>(player->experienceBillions)) + " REMAINDER " +
                           std::to_string(player->experienceRemainder) + "\r");
            runtime.tell_user(user);
        }

        // The first allocated pair is not read again, but the native subtraction
        // writes it and can also mutate the threshold allocation on a borrow.
        if (player->experienceBillions >= needed.billions)
        {
            if (player->experienceBillions == 0 && player->experienceRemainder < needed.remainder)
            {
                unusedDifference[1] = needed.remainder - player->experienceRemainder;
            }
        }
        else if (needed.billions != 0)
        {
            if (needed.remainder < player->experienceRemainder)
            {
                --needed.billions;
                needed.remainder += 1'000'000'000u;
            }
            unusedDifference[0] = needed.billions - player->experienceBillions;
            unusedDifference[1] = needed.remainder - player->experienceRemainder;
            while (unusedDifference[1] >= 1'000'000'000u)
            {
                unusedDifference[1] -= 1'000'000'000u;
                ++unusedDifference[0];
            }
        }
        allocatedNeeded[0] = needed.billions;
        allocatedNeeded[1] = needed.remainder;

        auto oldRemaining = static_cast<std::int32_t>(0u - player->legacyExperience);
        if (oldRemaining < 0)
        {
            oldRemaining = 0;
        }
        const auto oldPercent = calculate_experience_percent(player->legacyExperience, 0);
        const auto newPercent = calculate_split_experience_percent(
            player->experienceBillions, player->experienceRemainder, needed.billions, needed.remainder);

        auto remainingBillions = static_cast<std::int32_t>(needed.billions - player->experienceBillions);
        auto remainingRemainder = needed.remainder - player->experienceRemainder;
        if (static_cast<std::int32_t>(remainingRemainder) < 0)
        {
            --remainingBillions;
            remainingRemainder = (needed.remainder + 1'000'000'000u) - player->experienceRemainder;
        }
        if (remainingBillions < 0)
        {
            remainingBillions = 0;
            remainingRemainder = 0;
        }

        constexpr auto leadingGreen = "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr auto green = "\x1b[[\x1b[32m| \b \b \b]";
        constexpr auto cyan = "\x1b[[\x1b[36m| \b \b \b]";
        // Each summary line is one prf: "%sExp: %s%s %sLevel: %s%d%s Exp needed for next level: %s%s (%s) [...%%]\r".
        const auto summary = [&](const std::string &current, const std::string &remaining, const std::string &total,
                                 const std::string &percent)
        {
            return std::string(leadingGreen) + "Exp: " + cyan + current + " " + green + "Level: " + cyan +
                   std::to_string(player->level) + green + " Exp needed for next level: " + cyan + remaining + " (" +
                   total + ") [" + percent + "%]\r";
        };
        if (runtime.diagnosticsEnabled(user))
        {
            runtime.append("CMD EXP : OLD CALC USING SINGLE PLACE-HOLDER\r");
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
            runtime.append(summary(std::to_string(player->legacyExperience),
                                   std::to_string(static_cast<std::uint32_t>(oldRemaining)), "0",
                                   std::to_string(static_cast<std::int32_t>(oldPercent))));
            runtime.tell_user(user);
            runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
            runtime.append("CMD EXP : NEW CALC USING TWO PLACE-HOLDERS\r");
        }

        runtime.append(summary(formatSplitExperience(player->experienceBillions, player->experienceRemainder),
                               formatSplitExperience(static_cast<std::uint32_t>(remainingBillions), remainingRemainder),
                               formatSplitExperience(needed.billions, needed.remainder), std::to_string(newPercent)));
        runtime.tell_user(user);
        runtime.freeExperiencePair(allocatedNeeded);
        runtime.freeExperiencePair(unusedDifference);
        return 1;
    }

    // 0046898f. This command schedules a direction in +0x6f6; the later movement
    // tick performs the actual room transition.
    std::uint32_t cmd_move(PlayerRecord *player, std::int32_t direction, MoveCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        const int user = runtime.currentUser();
        player->movementBlockAt5F6 = 0;
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400U);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100U);

        if ((player->flagsAt7C8 & 0x20) != 0)
        {
            runtime.append("You can't seem to move anywhere!\r");
            runtime.tell_user(user);
            return 1;
        }
        if (!runtime.canMoveDirection(*player, direction))
        {
            runtime.append(kDirectionClearLine);
            runtime.append("There is no exit in that direction!\r");
            runtime.tell_user(user);
            const char *directionName = direction >= 0 && direction < 10 ? direction_name(direction) : "unknown";
            runtime.append(kDirectionClearLine);
            runtime.append(std::string(player->name) + " ran into the wall to the " + directionName + ".\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 10, 0, 1, 0xff);
            if ((player->flagsAt6F4 & 0x04) != 0)
            {
                runtime.append(kDirectionClearLine);
                runtime.append("You are no longer sneaking.\r");
                runtime.tell_user(user);
                player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x04U);
            }
            return 1;
        }

        if (player->followingUserAt6AA != -1)
        {
            runtime.removeFromGroup(user);
            player->followingUserAt6AA = -1;
        }
        if ((player->flagsAt6F4 & 0x04) != 0)
        {
            runtime.append(kMoveSneakWhite);
            runtime.append("Sneaking...\r");
            runtime.tell_user(user);
        }

        runtime.updateEncumbrance(*player);
        if (player->encumbrancePercent > 100)
        {
            runtime.append(kMoveWeightWhite);
            runtime.append("You are too heavy to move anywhere!\r");
            runtime.tell_user(user);
            return 1;
        }

        ++player->stateAt7C4;
        int delay = (player->flagsAt6F4 & 0x02) != 0 ? 2 : 1;
        if (player->encumbrancePercent > 66)
        {
            delay += (player->flagsAt6F4 & 0x02) != 0 ? 2 : 1;
        }
        if ((player->flagsAt7C8 & 0x02) != 0)
        {
            delay *= 2;
        }
        if ((player->flagsAt7C8 & 0x04) != 0)
        {
            delay /= 2;
        }
        if (delay < 1)
        {
            delay = 1;
        }
        if (player->stateAt7C4 > 2)
        {
            ++delay;
        }
        if (runtime.diagnosticsEnabled(user))
        {
            runtime.append("Delay: " + std::to_string(delay) + "\r");
            runtime.tell_user(user);
        }
        runtime.addDelay(user, static_cast<std::uint8_t>(delay));
        player->queuedExitAt6F6 = static_cast<std::int16_t>(direction);
        return 2;
    }

    // 00468bed. Disarm the two trap exit types, retaining their different failure
    // thresholds and effects. The type-nine success path intentionally does not
    // send its appended success text; that omission is present in the DLL.
    std::uint32_t cmd_disarm(PlayerRecord *player, MessageCache &messages, ExitUpdateQueue &updates,
                             DisarmCommandRuntime &runtime)
    {
        if (!player)
        {
            return 1;
        }

        std::int32_t parsedDirection = 0;
        if (runtime.parseCommand(parsedDirection, runtime.argument(2)) == 0 || parsedDirection < 0 ||
            parsedDirection >= 10)
        {
            return 1;
        }
        const auto direction = static_cast<std::size_t>(parsedDirection);
        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room)
        {
            return 1;
        }

        const auto type = room->exitTypes[direction];
        const auto state = static_cast<std::int16_t>(room->exitStates[direction]);
        if (type != 9 && type != 24)
        {
            sendDisarmFailure(direction_name(direction), runtime);
            return 1;
        }
        if (state != 0 && state != 3)
        {
            if (type == 9)
            {
                sendDisarmFailure(direction_name(direction), runtime);
            }
            return 1;
        }

        const auto roll = runtime.genrdn(0, 100);
        const auto skill = static_cast<std::int16_t>(player->baseTraps);
        if (roll < skill)
        {
            appendDisarmResult("You successfully disarmed the trap to the ", direction_name(direction), runtime);
            if (type == 24)
            {
                runtime.tell_user(runtime.currentUser());
            }
            markTrapDisarmed(*room, direction);

            if (type == 24)
            {
                if (auto *message = messages.get_message_data(room->exitVisibilityAt3B0[direction]))
                {
                    appendDisarmMessage(*message, *player, *room, direction, runtime);
                }
            }
            add_exit_to_list(room->roomNumber, room->mapNumber, static_cast<std::uint32_t>(direction), 1, updates,
                             runtime);
            return 1;
        }

        if (type == 9)
        {
            // A type-9 trap that resists by less than ten only reports the failure; a wider miss springs the trap
            // below without any failure text.
            if (roll - 10 < skill)
            {
                sendDisarmFailure(direction_name(direction), runtime);
                return 1;
            }
        }
        else
        {
            sendDisarmFailure(direction_name(direction), runtime);
        }
        if (auto *message = messages.get_message_data(room->exitMessages[direction]))
        {
            appendDisarmMessage(*message, *player, *room, direction, runtime);
        }

        if (state == 3)
        {
            runtime.moveUser(runtime.currentUser(), parsedDirection, 7);
            return 1;
        }

        const bool wasConscious = player->healthAtB0 > 0;
        if (type == 24)
        {
            runtime.roomCastOnUser(runtime.currentUser(), static_cast<std::uint16_t>(room->exitParameters[direction]));
        }
        else
        {
            const auto trapStrength = room->exitParameters[direction];
            const auto damage = runtime.genrdn(static_cast<std::int32_t>(trapStrength >> 1),
                                               static_cast<std::int32_t>(trapStrength + 1));
            player->healthAtB0 = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->healthAtB0) -
                                                           static_cast<std::uint16_t>(damage));
        }
        if (wasConscious && player->healthAtB0 < 1)
        {
            knock_player_down(-1, player, runtime, runtime);
        }
        return 1;
    }

} // namespace wccmmud
