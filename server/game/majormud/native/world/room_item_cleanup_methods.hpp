#pragma once

#include "command_methods.hpp"
#include "item_trail_methods.hpp"

namespace wccmmud
{

    class RoomItemCleanupRuntime : public RoomRecords
    {
        public:
            virtual ItemRecord *getItemForUpdate(std::uint32_t number) = 0;

            // Verified children, separable so a check can record them; the defaults call the production methods.
            virtual bool removeLogicalFromRoom(ItemRecord *item, std::uint32_t map, std::uint32_t room,
                                               RecordDatabase &owners, ItemOwnerRuntime &ownerRuntime)
            {
                return remove_logical_from_room(item, map, room, owners, ownerRuntime);
            }

            virtual bool disposeOfItemInRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item,
                                             std::int32_t uses, ItemDisposalState &disposal,
                                             RoomItemPlacement &placement)
            {
                return dispose_of_item_in_room(room, map, item, uses, disposal, *this, placement);
            }
    };

    // Recovered name for FUN_0046c241. Passing itemNumber zero clears both the
    // visible and hidden arrays, returning true for an existing room.
    bool remove_item_from_room_slots(std::uint32_t roomNumber, std::uint32_t mapNumber, std::uint32_t itemNumber,
                                     RoomItemCleanupRuntime &runtime, RecordDatabase &owners,
                                     ItemOwnerRuntime &ownerRuntime);

    // Recovered name for FUN_0046bffd. Moves currency and selected visible/hidden
    // items between two rooms on the same map.
    bool transfer_room_currency_and_limited_items(std::uint32_t sourceRoom, std::uint32_t mapNumber,
                                                  std::uint32_t destinationRoom, RoomItemCleanupRuntime &runtime,
                                                  RecordDatabase &owners, ItemOwnerRuntime &ownerRuntime,
                                                  ItemDisposalState &disposal, RoomItemPlacement &placement);

} // namespace wccmmud
