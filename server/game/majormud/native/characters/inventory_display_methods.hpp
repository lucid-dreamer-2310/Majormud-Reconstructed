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
};

void display_inventory_items(int playerUser, const CurrencyNames &names, CurrencyRates rates,
                             InventoryDisplayRuntime &runtime);

} // namespace wccmmud
