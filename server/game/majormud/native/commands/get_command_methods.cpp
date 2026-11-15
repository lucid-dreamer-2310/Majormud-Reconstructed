#include "get_command_methods.hpp"

#include <cstdint>
#include <limits>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr std::string_view clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view clearAndBrown = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                   "\x1b[[\x1b[0;33m| \b \b \b \b]";
        constexpr std::string_view normalWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";

        std::int32_t signed32(std::uint32_t value)
        {
            if (value <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
            {
                return static_cast<std::int32_t>(value);
            }
            return static_cast<std::int32_t>(static_cast<std::int64_t>(value) - 0x100000000LL);
        }

        struct CurrencyPile
        {
                std::uint32_t *player = nullptr;
                std::uint32_t *visible = nullptr;
                std::uint32_t *hidden = nullptr;
        };

        CurrencyPile currencyPile(PlayerRecord &player, RoomRecord &room, std::int32_t currency)
        {
            switch (currency)
            {
            case 0:
                return {&player.copper, &room.copperAt544, &room.hiddenCopperAt558};
            case 1:
                return {&player.silver, &room.silverAt540, &room.hiddenSilverAt554};
            case 2:
                return {&player.gold, &room.goldAt53C, &room.hiddenGoldAt550};
            case 3:
                return {&player.platinum, &room.platinumAt538, &room.hiddenPlatinumAt54C};
            case 4:
                return {&player.runic, &room.runicAt534, &room.hiddenRunicAt548};
            default:
                return {};
            }
        }

        std::string amountAndCurrency(std::uint32_t amount, std::int32_t currency, const CurrencyNames &names)
        {
            return std::to_string(amount) + " " +
                   std::string(proper_currency_name(static_cast<std::int32_t>(amount),
                                                    static_cast<std::size_t>(currency), names));
        }

        void returnOverweightCurrency(PlayerRecord &player, std::uint32_t maximumWeight, std::uint32_t &held,
                                      std::uint32_t &sourcePile, std::uint32_t &amount, GetCommandRuntime &runtime)
        {
            std::int32_t returned = 0;
            while (signed32(maximumWeight) < signed32(get_coin_weight(-1, &player, runtime) +
                                                      static_cast<std::uint32_t>(player.carriedItemWeight)) &&
                   held != 0 && returned < 500 && signed32(amount) > 0)
            {
                ++returned;
                --held;
                ++sourcePile;
                --amount;
            }
        }

        void finishGet(PlayerRecord &player, int user, GetCommandRuntime &runtime)
        {
            get_encumbrance_percent(-1, &player, runtime, runtime);
            runtime.calculateSecondaryStats(user, 2);
        }

        void reportCurrencyTaken(PlayerRecord &player, RoomRecord &room, std::int32_t currency, std::uint32_t amount,
                                 int user, GetCommandRuntime &runtime)
        {
            room.dirty = 1;
            runtime.append(clearLine);
            runtime.append(normalWhite);
            runtime.append("You picked up " + amountAndCurrency(amount, currency, runtime.currencyNames()) + "\r");
            runtime.tell_user(user);

            runtime.append(clearAndBrown);
            runtime.append(std::string(player.name) + " picks up some " +
                           runtime.currencyNames().plural[static_cast<std::size_t>(currency)] + ".\r");
            runtime.tell_room(player.mapNumber, player.roomNumber, user, -1, 20, 1, 1, 0xff);
        }

    } // namespace

    // 00461a94. Item lookup precedes currency parsing, so a room item named like
    // a currency wins. Every ordinary return updates encumbrance and stats.
    std::uint32_t cmd_get(PlayerRecord *player, GetCommandRuntime &runtime)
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
            runtime.append("Syntax: GET {Item Name}\r");
            runtime.tell_user(user);
            finishGet(*player, user, runtime);
            return 1;
        }

        runtime.rstrin();
        std::uint8_t wasHidden = 0;
        std::int32_t uses = 0;
        auto *item = remove_item_from_room(player->roomNumber, player->mapNumber, runtime.argument(1), &wasHidden,
                                           &uses, runtime, runtime, runtime, runtime);
        if (item)
        {
            const std::uint32_t itemNumber = item->number;
            if (!add_item_to_inventory(user, 0, uses, item, runtime, runtime, runtime, runtime, runtime, runtime))
            {
                (void)add_item_to_room(player->roomNumber, player->mapNumber, itemNumber, wasHidden != 0, uses, runtime,
                                       runtime, runtime, runtime);
            }
            else
            {
                // Native behavior: the DLL reloads this record and dereferences
                // it without checking for a failed cache lookup.
                item = const_cast<ItemRecord *>(runtime.get_item_data(itemNumber));
                runtime.append(clearLine);
                runtime.append("You took " + std::string(item->name) + ".\r");
                runtime.tell_user(user);
                runtime.append(clearAndBrown);
                runtime.append(std::string(player->name) + " picks up " + item->name + ".\r");
                runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 20, 1, 1, 0xff);
            }
            finishGet(*player, user, runtime);
            return 1;
        }

        const std::uint32_t maximumWeight = get_max_weight(-1, player, runtime, runtime);
        const std::uint32_t coinWeight = get_coin_weight(-1, player, runtime);
        std::uint32_t capacity = static_cast<std::uint32_t>(
            (maximumWeight - static_cast<std::uint32_t>(player->carriedItemWeight) - coinWeight) * 3u);
        if (signed32(capacity) < 0)
        {
            capacity = 0;
        }

        if (runtime.argumentCount() < 3)
        {
            if (runtime.argumentCount() != 2)
            {
                runtime.append(brightRed);
                runtime.append("You don't see " + std::string(runtime.argument(1)) + " here.\r");
                runtime.tell_user(user);
                finishGet(*player, user, runtime);
                return 1;
            }

            const auto currency = runtime.matchCurrency(runtime.argument(1));
            if (currency == -1)
            {
                runtime.append(brightRed);
                runtime.append("You don't see " + std::string(runtime.argument(1)) + " here.\r");
                runtime.tell_user(user);
                finishGet(*player, user, runtime);
                return 1;
            }

            auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
            if (!room)
            {
                return 0;
            }
            auto pile = currencyPile(*player, *room, currency);
            if (!pile.player)
            {
                runtime.internal_error("get currency", user);
                runtime.append(normalWhite);
                runtime.append("You don't see any " +
                               runtime.currencyNames().plural[static_cast<std::size_t>(currency)] + "\r");
                runtime.tell_user(user);
                finishGet(*player, user, runtime);
                return 1;
            }

            std::uint32_t amount = *pile.visible;
            if (signed32(capacity) < signed32(amount))
            {
                amount = capacity;
            }
            const bool found = signed32(amount) > 0;
            if (found)
            {
                *pile.player += amount;
                *pile.visible -= amount;
                returnOverweightCurrency(*player, maximumWeight, *pile.player, *pile.visible, amount, runtime);
                reportCurrencyTaken(*player, *room, currency, amount, user, runtime);
            }
            else
            {
                runtime.append(normalWhite);
                runtime.append("You don't see any " +
                               runtime.currencyNames().plural[static_cast<std::size_t>(currency)] + "\r");
                runtime.tell_user(user);
            }

            finishGet(*player, user, runtime);
            return 1;
        }

        const std::int32_t parsedAmount = runtime.parseNumber(runtime.argument(1));
        if (parsedAmount < 1 || parsedAmount > 99998)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: GET {Amount} {Currency}\r");
            runtime.tell_user(user);
            finishGet(*player, user, runtime);
            return 1;
        }

        std::uint32_t amount = static_cast<std::uint32_t>(parsedAmount);
        if (signed32(capacity) < signed32(amount))
        {
            amount = capacity;
        }
        const auto currency = runtime.matchCurrency(runtime.argument(2));
        if (currency == -1)
        {
            runtime.append(brightRed);
            runtime.append("Syntax: GET " + std::to_string(amount) + " {Currency}\r");
            runtime.tell_user(user);
            finishGet(*player, user, runtime);
            return 1;
        }

        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room)
        {
            return 0;
        }
        auto pile = currencyPile(*player, *room, currency);
        if (!pile.player)
        {
            runtime.internal_error("get currency", user);
            runtime.append(normalWhite);
            runtime.append("You don't see " + amountAndCurrency(amount, currency, runtime.currencyNames()) + "\r");
            runtime.tell_user(user);
            finishGet(*player, user, runtime);
            return 1;
        }

        std::uint32_t *sourcePile = nullptr;
        if (*pile.visible < amount)
        {
            if (amount <= *pile.hidden)
            {
                sourcePile = pile.hidden;
            }
        }
        else
        {
            sourcePile = pile.visible;
        }

        if (sourcePile)
        {
            *pile.player += amount;
            *sourcePile -= amount;
            returnOverweightCurrency(*player, maximumWeight, *pile.player, *sourcePile, amount, runtime);
            reportCurrencyTaken(*player, *room, currency, amount, user, runtime);
        }
        else
        {
            runtime.append(normalWhite);
            runtime.append("You don't see " + amountAndCurrency(amount, currency, runtime.currencyNames()) + "\r");
            runtime.tell_user(user);
        }

        finishGet(*player, user, runtime);
        return 1;
    }

} // namespace wccmmud
