#pragma once

#include "command_methods.hpp"
#include "item_trail_methods.hpp"

namespace wccmmud
{

class RoomItemCleanupRuntime : public RoomRecords
{
    public:
        virtual ItemRecord *getItemForUpdate(std::uint32_t number) = 0;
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
