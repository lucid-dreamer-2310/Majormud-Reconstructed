#pragma once

#include "item_inventory_methods.hpp"
#include "support_methods.hpp"

namespace wccmmud
{

// Host services used directly by rob_user. The DLL reads these from process
// globals and from the current WGServer terminal entry.
class RobUserRuntime : public InventorySearchRuntime,
                       public RoomRecords,
                       public RandomSource,
                       public UserAbilities,
                       public RecordDatabase,
                       public ItemOwnerRuntime,
                       public EvilEntryMemory
{
    public:
        virtual bool privilegedUser(int user) const = 0;
        virtual std::int32_t maximumHostileLevelDifference() const = 0;
        virtual bool arenaRoomRestrictionsEnabled() const = 0;
        virtual EvilPointState &evilPointState() = 0;
        virtual void updateAllowedWornItems(PlayerRecord &player, int user) = 0;
        virtual void prfPrompt(int user) = 0;
        virtual const CurrencyNames &currencyNames() const = 0;
};

// 0041f48d. itemQuery is mutable because the inventory search edits it in
// place. A null query invokes the DLL's random currency/item selection path.
void rob_user(int targetUser, char *itemQuery, MultipleOptions &options, RobUserRuntime &runtime);

} // namespace wccmmud
