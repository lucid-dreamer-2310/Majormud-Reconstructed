#pragma once

#include "auxiliary_caches.hpp"
#include "command_methods.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace wccmmud
{

    // Recovered names for internal helpers FUN_0043b2e2 and FUN_0043b32a.
    const char *reverse_text(std::string_view text);
    std::string format_unsigned_with_commas(std::uint32_t value);

    class EconomyRuntime : public BufferedGameOutput
    {
        public:
            virtual void savePlayer(int user) = 0;

            virtual void beginCreditContext() = 0;     // setmbk(message block)
            virtual bool borrowingEnabled() const = 0; // haskey(configured option)
            virtual bool hasCredits(int user, std::uint32_t amount) = 0;
            // Positive values charge credits; negative values return credits.
            virtual void adjustCredits(int user, std::int32_t signedCharge) = 0;
            virtual void endCreditContext() = 0;
            virtual std::uint32_t creditsPerCopper() const = 0;
    };

    class EconomyCommandRuntime : public EconomyRuntime
    {
        public:
            virtual void tell_room(std::uint32_t map, std::uint32_t room, int argument3, int argument4, int argument5,
                                   std::uint8_t argument6, std::uint8_t argument7, std::uint8_t argument8) = 0;
    };

    class ShopDisplayRuntime : public BufferedGameOutput
    {
        public:
            virtual bool diagnosticsEnabled(int user) const = 0;
            virtual bool userCanUse(const PlayerRecord &player, const ItemRecord &item) = 0;
            virtual bool spellTooPowerful() const = 0;
            virtual void internalError(std::string_view message, int user) = 0;
    };

    void display_shop_items(std::uint32_t shopNumber, int user, ShopRecords &shops, PlayerRecords &players,
                            ItemRecords &items, const CurrencyNames &names, ShopDisplayRuntime &runtime);

    bool deduct_currency(int user, Currency requested, bool describe, PlayerRecords &players,
                         BufferedGameOutput &output, const CurrencyNames &names, CurrencyRates rates = {});

    std::uint32_t deposit_gold(std::uint32_t shopNumber, int user, std::uint32_t amount, PlayerRecords &players,
                               BankbookCache &bankbooks, EconomyRuntime &runtime, const CurrencyNames &names,
                               CurrencyRates rates = {});
    std::uint32_t withdraw_gold(std::uint32_t shopNumber, int user, std::uint32_t amount, PlayerRecords &players,
                                BankbookCache &bankbooks, EconomyRuntime &runtime, const CurrencyNames &names,
                                CurrencyRates rates = {});
    std::uint32_t borrow_gold(std::uint32_t shopNumber, int user, std::uint32_t amount, PlayerRecords &players,
                              BankbookCache &bankbooks, EconomyRuntime &runtime, CurrencyRates rates = {});
    std::uint32_t repay_gold(std::uint32_t shopNumber, int user, std::uint32_t amount, PlayerRecords &players,
                             BankbookCache &bankbooks, EconomyRuntime &runtime, const CurrencyNames &names,
                             CurrencyRates rates = {});

    void display_bank_balance(std::uint32_t shopNumber, int user, PlayerRecords &players, ShopRecords &shops,
                              BankbookCache &bankbooks, EconomyRuntime &runtime, const CurrencyNames &names);
    void display_users_bankbooks(int user, PlayerRecords &players, ShopRecords &shops, BankbookCache &bankbooks,
                                 EconomyRuntime &runtime, const CurrencyNames &names);
    std::uint32_t get_users_bankbook_balance(int user, PlayerRecords &players, BankbookCache &bankbooks);

    bool cmd_bankbook(PlayerRecord *player, int argumentCount, const char *secondArgument, int user,
                      PlayerRecords &players, RoomRecords &rooms, ShopRecords &shops, BankbookCache &bankbooks,
                      EconomyRuntime &runtime, const CurrencyNames &names);

    bool cmd_deposit(PlayerRecord *player, int argumentCount, const char *amountArgument, int user,
                     PlayerRecords &players, RoomRecords &rooms, ShopRecords &shops, BankbookCache &bankbooks,
                     EconomyCommandRuntime &runtime, const CurrencyNames &names, CurrencyRates rates = {});
    bool cmd_withdraw(PlayerRecord *player, int argumentCount, const char *amountArgument, int user,
                      PlayerRecords &players, RoomRecords &rooms, ShopRecords &shops, BankbookCache &bankbooks,
                      EconomyCommandRuntime &runtime, const CurrencyNames &names, CurrencyRates rates = {});

} // namespace wccmmud
