#include "economy_methods.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto bankHeader = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                    "\x1b[[\x1b[0;36m| \b \b \b \b]";
        constexpr auto clearToColumn = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto errorHeader = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto brightWhite = "\x1b[[\x1b[1;37m| \b \b \b \b]";
        constexpr auto normalColour = "\x1b[[\x1b[0m| \b \b \b]";

        std::string unsigned_text(std::uint32_t value)
        {
            return std::to_string(value);
        }

        Currency copper_request(std::uint32_t amount)
        {
            Currency requested{};
            requested.copper = amount;
            return requested;
        }

        std::uint32_t command_amount(const char *text)
        {
            if (!text || std::strlen(text) >= 10)
            {
                return 0;
            }
            return static_cast<std::uint32_t>(std::strtol(text, nullptr, 10));
        }

        void bank_command_error(EconomyRuntime &runtime, int user, std::string_view message)
        {
            runtime.append(errorHeader);
            runtime.append(message);
            runtime.tell_user(user);
        }

    } // namespace

    // 0043b2e2. Each call clears and reuses the same 100-byte global scratch.
    const char *reverse_text(std::string_view text)
    {
        static char scratch[100]{};
        std::memset(scratch, 0, sizeof scratch);
        // Native writes all 100 bytes for a 100-character input, leaving no
        // terminator. Longer inputs overflow the original's adjacent globals;
        // that out-of-bounds effect remains unresolved in the readable host.
        const auto end = text.find('\0');
        const auto length = std::min(end == std::string_view::npos ? text.size() : end, sizeof scratch);
        for (std::size_t i = 0; i < length; ++i)
        {
            scratch[i] = text[length - i - 1];
        }
        return scratch;
    }

    // 0043b32a. The native helper formats unsigned decimal text, reverses it,
    // inserts a comma after every third digit, then reverses it again.
    std::string format_unsigned_with_commas(std::uint32_t value)
    {
        const std::string reversed(reverse_text(std::to_string(value)));
        std::string grouped;
        grouped.reserve(reversed.size() + reversed.size() / 3);
        for (std::size_t index = 0; index < reversed.size(); ++index)
        {
            grouped.push_back(reversed[index]);
            if ((index + 1) % 3 == 0 && index + 1 < reversed.size())
            {
                grouped.push_back(',');
            }
        }
        return reverse_text(grouped);
    }

    // 0041edca. The routine spends the largest available denominations first. If
    // exact payment is impossible, it breaks one successively larger coin and
    // restarts at runic. The counts describe the coins actually removed after all
    // change-making steps.
    bool deduct_currency(int user, Currency requested, bool describe, PlayerRecords &players,
                         BufferedGameOutput &output, const CurrencyNames &names, CurrencyRates rates)
    {
        auto *player = players.get_player(user);
        if (!player || !check_currency(user, requested, players, rates))
        {
            return false;
        }

        std::uint32_t remaining = convert_currency(requested, rates);
        const std::uint32_t silverValue = rates.copperPerSilver;
        const std::uint32_t goldValue = rates.silverPerGold * silverValue;
        const std::uint32_t platinumValue = rates.goldPerPlatinum * goldValue;
        const std::uint32_t runicValue = rates.platinumPerRunic * platinumValue;
        Currency removed{};

        const auto spend = [&](std::uint32_t unit, std::uint32_t &held, std::uint32_t &count)
        {
            while (unit <= remaining && held != 0)
            {
                remaining -= unit;
                --held;
                ++count;
            }
        };

        do
        {
            spend(runicValue, player->runic, removed.runic);
            spend(platinumValue, player->platinum, removed.platinum);
            spend(goldValue, player->gold, removed.gold);
            spend(silverValue, player->silver, removed.silver);
            spend(1, player->copper, removed.copper);

            if (remaining != 0)
            {
                if (player->silver != 0)
                {
                    player->copper += rates.copperPerSilver;
                    --player->silver;
                }
                else if (player->gold != 0)
                {
                    player->silver += rates.silverPerGold;
                    --player->gold;
                }
                else if (player->platinum != 0)
                {
                    player->gold += rates.goldPerPlatinum;
                    --player->platinum;
                }
                else if (player->runic != 0)
                {
                    player->platinum += rates.platinumPerRunic;
                    --player->runic;
                }
                else
                {
                    // Reachable only through the converter's original overflow
                    // behavior or invalid zero conversion rates.
                    remaining = 0;
                }
            }
        } while (remaining != 0);

        if (describe)
        {
            bool wroteAny = false;
            const auto appendAmount = [&](std::uint32_t amount, std::size_t index)
            {
                if (amount == 0)
                {
                    return;
                }
                if (wroteAny)
                {
                    output.append(",");
                }
                // One prf(" %s %s") per denomination (0047f718). 0041EF73 pushes
                // DAT_00482CDC directly for runic coins; the other four
                // denominations call proper_currency_name.
                std::string text(" ");
                text += unsigned_text(amount);
                text += ' ';
                text += index == 4 ? std::string_view(names.plural[4])
                                   : proper_currency_name(static_cast<std::int32_t>(amount), index, names);
                output.append(text);
                wroteAny = true;
            };
            appendAmount(removed.runic, 4);
            appendAmount(removed.platinum, 3);
            appendAmount(removed.gold, 2);
            appendAmount(removed.silver, 1);
            appendAmount(removed.copper, 0);
            if (!wroteAny)
            {
                output.append(" nothing");
            }
        }
        return true;
    }

    // 0041d4cc.
    std::uint32_t deposit_gold(std::uint32_t shopNumber, int user, std::uint32_t amount, PlayerRecords &players,
                               BankbookCache &bankbooks, EconomyRuntime &runtime, const CurrencyNames &names,
                               CurrencyRates rates)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return 0;
        }
        auto *book = bankbooks.get_bankbook_data(player->bbsName, shopNumber);
        if (!book || !check_currency(user, copper_request(amount), players, rates))
        {
            return 0;
        }

        runtime.append(bankHeader);
        const auto newBalance = static_cast<std::uint32_t>(book->cash + amount);
        if (newBalance > book->cash)
        {
            runtime.append("You deposit");
            deduct_currency(user, copper_request(amount), true, players, runtime, names, rates);
            runtime.append(".\r");
            runtime.tell_user(user);
            book->cash = newBalance;
            book->dirty = 1;
        }
        else
        {
            runtime.append("The bank cannot accept your deposit at this time.\r");
            runtime.tell_user(user);
        }
        cleanup_currency(user, players, rates);
        runtime.savePlayer(user);
        // The DLL reports the request after either the success or overflow branch.
        return amount;
    }

    // 0041d590.
    std::uint32_t withdraw_gold(std::uint32_t shopNumber, int user, std::uint32_t amount, PlayerRecords &players,
                                BankbookCache &bankbooks, EconomyRuntime &runtime, const CurrencyNames &names,
                                CurrencyRates rates)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return 0;
        }
        auto *book = bankbooks.get_bankbook_data(player->bbsName, shopNumber);
        if (!book || amount > book->cash)
        {
            return 0;
        }

        player->copper += amount;
        runtime.append(bankHeader);
        runtime.append("You withdrew ");
        runtime.append(unsigned_text(amount));
        runtime.append(" ");
        runtime.append(proper_currency_name(static_cast<std::int32_t>(amount), 0, names));
        runtime.append(".\r");
        runtime.tell_user(user);
        book->cash -= amount;
        book->dirty = 1;
        cleanup_currency(user, players, rates);
        runtime.savePlayer(user);
        return amount;
    }

    // 0041d62a.
    std::uint32_t borrow_gold(std::uint32_t shopNumber, int user, std::uint32_t amount, PlayerRecords &players,
                              BankbookCache &bankbooks, EconomyRuntime &runtime, CurrencyRates rates)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return 0;
        }
        auto *book = bankbooks.get_bankbook_data(player->bbsName, shopNumber);
        runtime.beginCreditContext();
        if (!book || !runtime.borrowingEnabled())
        {
            runtime.append("You are not allowed to borrow any money.\r");
            runtime.tell_user(user);
            runtime.endCreditContext();
            return 0;
        }

        // The native return register is assigned before the credit test.
        const auto result = amount;
        if (!runtime.hasCredits(user, amount))
        {
            runtime.append("You do not have sufficient credits to borrow that amount!\r");
            runtime.tell_user(user);
        }
        else
        {
            const auto charged = amount * runtime.creditsPerCopper();
            runtime.adjustCredits(user, static_cast<std::int32_t>(charged));
            runtime.append("Your account has been charged ");
            runtime.append(unsigned_text(charged));
            runtime.append(" credits as collateral.\r");
            runtime.tell_user(user);
            player->copper += amount;
            book->loanBalance += amount;
            book->dirty = 1;
            cleanup_currency(user, players, rates);
        }
        runtime.endCreditContext();
        return result;
    }

    // 0041d727.
    std::uint32_t repay_gold(std::uint32_t shopNumber, int user, std::uint32_t amount, PlayerRecords &players,
                             BankbookCache &bankbooks, EconomyRuntime &runtime, const CurrencyNames &names,
                             CurrencyRates rates)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return 0;
        }
        auto *book = bankbooks.get_bankbook_data(player->bbsName, shopNumber);
        if (!book || !check_currency(user, copper_request(amount), players, rates))
        {
            return 0;
        }

        const auto repaid = std::min(amount, book->loanBalance);
        const auto returnedCredits = repaid * runtime.creditsPerCopper();
        runtime.adjustCredits(user, -static_cast<std::int32_t>(returnedCredits));
        runtime.append("Your account has been given ");
        runtime.append(unsigned_text(returnedCredits));
        runtime.append(" credits.\rThank you for repaying your loan.\r");
        runtime.tell_user(user);

        // The original removes the requested amount, even if only part of it was
        // needed to clear the loan.
        deduct_currency(user, copper_request(amount), false, players, runtime, names, rates);
        book->loanBalance -= repaid;
        book->dirty = 1;
        cleanup_currency(user, players, rates);
        return repaid;
    }

    // 0043b3df.
    void display_bank_balance(std::uint32_t shopNumber, int user, PlayerRecords &players, ShopRecords &shops,
                              BankbookCache &bankbooks, EconomyRuntime &runtime, const CurrencyNames &names)
    {
        auto *player = players.get_player(user);
        auto *shop = shops.get_shop_data(shopNumber);
        if (!shop || !player || shop->typeAtCC != 7)
        {
            return;
        }
        auto *book = bankbooks.get_bankbook_data(player->bbsName, shopNumber);
        if (!book)
        {
            return;
        }

        runtime.append(clearToColumn);
        runtime.append("Your balance at ");
        runtime.append(shop->name);
        runtime.append(" (#");
        runtime.append(unsigned_text(shopNumber));
        runtime.append(") is:\rOn deposit: ");
        runtime.append(unsigned_text(book->cash));
        runtime.append(" ");
        runtime.append(proper_currency_name(static_cast<std::int32_t>(book->cash), 0, names));
        runtime.append(" [");
        runtime.append(brightWhite);
        runtime.append(format_unsigned_with_commas(book->cash / 100u));
        runtime.append(".");
        char remainder[3]{};
        std::snprintf(remainder, sizeof remainder, "%02u", book->cash % 100u);
        runtime.append(remainder);
        runtime.append(" ");
        runtime.append(normalColour);
        runtime.append(proper_currency_name(static_cast<std::int32_t>(book->cash), 2, names));
        runtime.append("]\r");
        // The DLL flushes to the global current user rather than param_2.
        runtime.tell_user(runtime.currentUser());
    }

    // 00433378.
    void display_users_bankbooks(int user, PlayerRecords &players, ShopRecords &shops, BankbookCache &bankbooks,
                                 EconomyRuntime &runtime, const CurrencyNames &names)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }
        bankbooks.visit_user_bankbooks(
            player->bbsName, [&](const BankbookRecord &book)
            { display_bank_balance(book.shopNumber, user, players, shops, bankbooks, runtime, names); });
    }

    // 00433462.
    std::uint32_t get_users_bankbook_balance(int user, PlayerRecords &players, BankbookCache &bankbooks)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return 0;
        }
        std::uint32_t total = 0;
        bankbooks.visit_user_bankbooks(player->bbsName,
                                       [&](const BankbookRecord &book)
                                       {
                                           const auto candidate = static_cast<std::uint32_t>(total + book.cash);
                                           if (total < candidate)
                                           {
                                               total = candidate;
                                           }
                                       });
        return total;
    }

    // 00439eb5. Shop type 7 displays banking text. Type 11 is a gang shop whose
    // first ten slots reuse restock fields for base cost and currency index.
    void display_shop_items(std::uint32_t shopNumber, int user, ShopRecords &shops, PlayerRecords &players,
                            ItemRecords &items, const CurrencyNames &names, ShopDisplayRuntime &runtime)
    {
        auto *shop = shops.get_shop_data(shopNumber);
        auto *player = players.get_player(user);
        if (!shop || !player)
        {
            runtime.internalError("display_shop_items", runtime.currentUser());
            return;
        }

        constexpr auto white = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto green = "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr auto cyan = "\x1b[[\x1b[36m| \b \b \b]";
        // The item rows use the plain green (0x482ea6), not the header green (0x483538).
        constexpr auto rowGreen = "\x1b[[\x1b[32m| \b \b \b]";
        constexpr auto brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        if (shop->typeAtCC == 7)
        {
            // Five native prf calls.
            runtime.append(white);
            runtime.append(clearLine);
            runtime.append("Banking services:\r");
            runtime.append("Deposit Rate: ??\r");
            runtime.append("Loan Rate: ??\r");
            runtime.tell_user(user);
            return;
        }

        const bool gangShop = shop->typeAtCC == 11;
        const std::size_t slotCount = gangShop ? 10 : 20;
        bool wroteHeader = false;
        const auto currencyName = [&](std::uint16_t index) -> std::string_view
        { return index < names.plural.size() ? names.plural[index] : std::string_view{}; };
        for (std::size_t slot = 0; slot < slotCount; ++slot)
        {
            if (shop->itemIds[slot] == 0 || shop->currentStock[slot] == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(shop->itemIds[slot]);
            if (!item)
            {
                continue;
            }

            if (!wroteHeader)
            {
                runtime.append(white);
                runtime.append(clearLine);
                runtime.append("The following items are for sale here:\r\r");
                // One native prf: "%sItem                          %sQuantity    Price\r".
                runtime.append(std::string(green) + "Item                          " + cyan + "Quantity    Price\r");
                runtime.append("------------------------------------------------------\r");
                wroteHeader = true;
            }

            const std::uint16_t baseCost = gangShop ? shop->restockIntervalMinutes[slot] : item->baseCostAt322;
            const std::uint16_t currency = gangShop ? shop->restockAmounts[slot] : item->currencyIndexAt429;
            if (gangShop && runtime.diagnosticsEnabled(user))
            {
                runtime.append(white);
                // One native prf: "GANGSHOP %d - BASE COST %u\r".
                runtime.append("GANGSHOP " + std::to_string(slot) + " - BASE COST " + std::to_string(baseCost) + "\r");
                if (baseCost == 0)
                {
                    runtime.append(brightRed);
                    runtime.append("NO COST FOUND\r");
                }
                runtime.append(white);
                // One native prf: "GANGSHOP %d - CURRENCY INDEX %u CURRENCY %-8s\r".
                std::ostringstream diagnostic;
                diagnostic << "GANGSHOP " << slot << " - CURRENCY INDEX " << currency << " CURRENCY " << std::left
                           << std::setw(8) << std::string(currencyName(currency)) << "\r";
                runtime.append(diagnostic.str());
                if (currency == 0)
                {
                    runtime.append(brightRed);
                    runtime.append("NO CURRENCY FOUND\r");
                }
                runtime.tell_user(user);
            }

            std::ostringstream line;
            line << rowGreen << std::left << std::setw(29)
                 << std::string(item->name, std::min<std::size_t>(29, std::strlen(item->name))) << ' ' << cyan
                 << std::left << std::setw(8) << static_cast<unsigned>(shop->currentStock[slot]);
            if (baseCost == 0)
            {
                line << "     Free";
            }
            else
            {
                const auto price =
                    static_cast<std::uint32_t>(static_cast<std::uint32_t>(shop->markupPercentAtD2 + 100U) *
                                               static_cast<std::uint32_t>(baseCost)) /
                    100U;
                line << ' ' << std::right << std::setw(5) << price << ' ' << std::left << std::setw(8)
                     << currencyName(currency);
            }
            runtime.append(line.str());
            runtime.tell_user(user);

            if (runtime.userCanUse(*player, *item))
            {
                runtime.append("\r");
            }
            else if (runtime.spellTooPowerful())
            {
                runtime.append(" (Too powerful)\r");
            }
            else
            {
                runtime.append(" (You can't use)\r");
            }
            runtime.tell_user(user);
        }
    }

    // 004688b7.
    bool cmd_bankbook(PlayerRecord *player, int argumentCount, const char *secondArgument, int user,
                      PlayerRecords &players, RoomRecords &rooms, ShopRecords &shops, BankbookCache &bankbooks,
                      EconomyRuntime &runtime, const CurrencyNames &names)
    {
        if (!player)
        {
            return false;
        }
        ShopRecord *bank = nullptr;
        if (auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber); room && room->roomType == 1)
        {
            bank = shops.get_shop_data(room->shopIdAt440);
        }

        if (!bank || bank->typeAtCC != 7)
        {
            if (argumentCount == 2)
            {
                const auto number =
                    static_cast<std::uint32_t>(std::strtol(secondArgument ? secondArgument : "", nullptr, 10));
                display_bank_balance(number, user, players, shops, bankbooks, runtime, names);
            }
            else
            {
                display_users_bankbooks(user, players, shops, bankbooks, runtime, names);
            }
        }
        else if (argumentCount == 1)
        {
            display_bank_balance(bank->number, user, players, shops, bankbooks, runtime, names);
        }
        else
        {
            runtime.append(errorHeader);
            runtime.append("Syntax: BANKBOOK\r");
            runtime.tell_user(user);
        }
        return true;
    }

    // 00468529. DEPOSIT accepts extra arguments but reads only argument one.
    bool cmd_deposit(PlayerRecord *player, int argumentCount, const char *amountArgument, int user,
                     PlayerRecords &players, RoomRecords &rooms, ShopRecords &shops, BankbookCache &bankbooks,
                     EconomyCommandRuntime &runtime, const CurrencyNames &names, CurrencyRates rates)
    {
        if (!player)
        {
            return false;
        }
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);

        const auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        auto *bank = room && room->roomType == 1 ? shops.get_shop_data(room->shopIdAt440) : nullptr;
        if (!bank || bank->typeAtCC != 7)
        {
            bank_command_error(runtime, user, "You cannot DEPOSIT if you are not in a bank!\r");
            return true;
        }
        if (argumentCount < 2)
        {
            bank_command_error(runtime, user, "Syntax: DEPOSIT {Amount to deposit in copper}\r");
            return true;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        const auto amount = command_amount(amountArgument);
        if (amount == 0)
        {
            bank_command_error(runtime, user, "Please specify a more reasonable amount.\r");
            return true;
        }

        deposit_gold(bank->number, user, amount, players, bankbooks, runtime, names, rates);
        runtime.append(clearToColumn);
        runtime.append(std::string("You see ") + player->name + " making a deposit.\r");
        runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
        return true;
    }

    // 004686df. WITHDRAW requires exactly one amount argument.
    bool cmd_withdraw(PlayerRecord *player, int argumentCount, const char *amountArgument, int user,
                      PlayerRecords &players, RoomRecords &rooms, ShopRecords &shops, BankbookCache &bankbooks,
                      EconomyCommandRuntime &runtime, const CurrencyNames &names, CurrencyRates rates)
    {
        if (!player)
        {
            return false;
        }
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);

        const auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
        auto *bank = room && room->roomType == 1 ? shops.get_shop_data(room->shopIdAt440) : nullptr;
        if (!bank || bank->typeAtCC != 7)
        {
            bank_command_error(runtime, user, "You cannot WITHDRAW if you are not in a bank!\r");
            return true;
        }
        if (argumentCount != 2)
        {
            bank_command_error(runtime, user, "Syntax: WITHDRAW {Amount to withdraw in copper}\r");
            return true;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        const auto amount = command_amount(amountArgument);
        if (amount == 0)
        {
            bank_command_error(runtime, user, "Please specify a more reasonable amount.\r");
            return true;
        }

        withdraw_gold(bank->number, user, amount, players, bankbooks, runtime, names, rates);
        runtime.append(clearToColumn);
        runtime.append(std::string("You see ") + player->name + " making a withdrawal.\r");
        runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
        return true;
    }

} // namespace wccmmud
