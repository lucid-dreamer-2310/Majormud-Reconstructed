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

            // Verified children, reached through default virtuals so a check can record them.
            virtual bool robTargetAllowed(const PlayerRecord &robber, const PlayerRecord &victim, int user,
                                          int targetUser);
            virtual std::uint8_t robAddEvilPoints(int user, int targetUser, std::uint8_t mode);
            virtual int robMatchCurrency(char *query);
            virtual const ItemRecord *robFindItem(int targetUser, char *query, std::int32_t *uses,
                                                  MultipleOptions &options);
            virtual void robTerminateMatches(MultipleOptions &options);
            virtual bool robItemHasAbility(const ItemRecord *item);
            virtual void robRemoveItem(int targetUser, std::uint32_t itemNumber, std::int32_t *uses);
            virtual bool robAddItem(int user, std::int32_t uses, ItemRecord *item);
    };

    // 0041f48d. itemQuery is mutable because the inventory search edits it in
    // place. A null query invokes the DLL's random currency/item selection path.
    void rob_user(int targetUser, char *itemQuery, MultipleOptions &options, RobUserRuntime &runtime);

} // namespace wccmmud
