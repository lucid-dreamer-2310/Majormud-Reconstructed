#pragma once

#include "character_methods.hpp"
#include "item_inventory_methods.hpp"
#include "item_trail_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    class GetCommandRuntime : public RoomBroadcast,
                              public PlayerRecords,
                              public ItemRecords,
                              public RoomRecords,
                              public UserAbilities,
                              public RecordDatabase,
                              public RoomItemRuntime
    {
        public:
            virtual std::int32_t argumentCount() const = 0;
            virtual const char *argument(std::int32_t index) const = 0;
            virtual void rstrin() = 0;
            virtual std::int32_t parseNumber(const char *text) const = 0;
            // Native match_string uses the five plural currency names. Implementations
            // return -1 for no match and 0 through 4 for a matched denomination.
            virtual std::int32_t matchCurrency(const char *text) const = 0;
            virtual const CurrencyNames &currencyNames() const = 0;
            virtual void calculateSecondaryStats(int user, std::int32_t mode) = 0;
    };

    // 00461a94. Pick up one room item or a visible/searched currency pile.
    std::uint32_t cmd_get(PlayerRecord *player, GetCommandRuntime &runtime);

} // namespace wccmmud
