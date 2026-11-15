#pragma once

#include "player_listing_methods.hpp"

namespace wccmmud
{

    class InventoryDisplayRuntime : public BufferedGameOutput,
                                    public PlayerRecords,
                                    public ItemRecords,
                                    public UserAbilities
    {
        public:
            virtual void setTerminalWidth(int user, std::uint8_t width) = 0;
            // Verified children of display_inventory_items, separable so a check can record them; the defaults call
            // the production methods with this runtime.
            virtual void displayUsersKeys(int user);
            virtual std::uint32_t userCurrency(int user, CurrencyRates rates);
            virtual std::int32_t encumbrancePercent(PlayerRecord &player);
            virtual std::uint32_t maxWeight(PlayerRecord &player);
            virtual std::uint32_t coinWeight(PlayerRecord &player);
    };

    void display_inventory_items(int playerUser, const CurrencyNames &names, CurrencyRates rates,
                                 InventoryDisplayRuntime &runtime);

} // namespace wccmmud
