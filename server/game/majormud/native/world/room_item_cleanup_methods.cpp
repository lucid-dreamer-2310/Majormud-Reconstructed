#include "room_item_cleanup_methods.hpp"

namespace wccmmud
{

    // 0046c241. The zero-ID branch deliberately recurses for each occupied slot
    // and ignores the recursive return value, as confirmed by IDA's three pushes.
    bool remove_item_from_room_slots(std::uint32_t roomNumber, std::uint32_t mapNumber, std::uint32_t itemNumber,
                                     RoomItemCleanupRuntime &runtime, RecordDatabase &owners,
                                     ItemOwnerRuntime &ownerRuntime)
    {
        auto *room = runtime.get_room_data(roomNumber, mapNumber);
        if (!room)
        {
            return false;
        }
        if (itemNumber == 0)
        {
            for (const auto id : room->visibleItemIdsAt470)
            {
                if (id != 0)
                {
                    remove_item_from_room_slots(roomNumber, mapNumber, id, runtime, owners, ownerRuntime);
                }
            }
            for (const auto id : room->hiddenItemIdsAt4D8)
            {
                if (id != 0)
                {
                    remove_item_from_room_slots(roomNumber, mapNumber, id, runtime, owners, ownerRuntime);
                }
            }
            return true;
        }

        auto *item = runtime.getItemForUpdate(itemNumber);
        if (!item)
        {
            return false;
        }
        bool found = false;
        for (std::size_t slot = 0; slot < 17; ++slot)
        {
            if (room->visibleItemIdsAt470[slot] != itemNumber)
            {
                continue;
            }
            found = true;
            if (item->gameLimit != 0)
            {
                const int copies = static_cast<int>(room->visibleItemDuplicatesAt574[slot]) + 1;
                for (int copy = 0; copy < copies; ++copy)
                {
                    runtime.removeLogicalFromRoom(item, mapNumber, roomNumber, owners, ownerRuntime);
                }
            }
            room->dirty = 1;
            room->visibleItemIdsAt470[slot] = 0;
            room->visibleItemUsesAt4B4[slot] = -1;
            room->visibleItemDuplicatesAt574[slot] = 0;
        }
        for (std::size_t slot = 0; slot < 15; ++slot)
        {
            if (room->hiddenItemIdsAt4D8[slot] != itemNumber)
            {
                continue;
            }
            found = true;
            if (item->gameLimit != 0)
            {
                const int copies = static_cast<int>(room->hiddenItemDuplicatesAt596[slot]) + 1;
                for (int copy = 0; copy < copies; ++copy)
                {
                    runtime.removeLogicalFromRoom(item, mapNumber, roomNumber, owners, ownerRuntime);
                }
            }
            room->dirty = 1;
            room->hiddenItemIdsAt4D8[slot] = 0;
            room->hiddenItemUsesAt514[slot] = -1;
            room->hiddenItemDuplicatesAt596[slot] = 0;
        }
        return found;
    }

    // 0046bffd. Destination/source field updates are kept separate so the native
    // same-room case also clears currency after adding it to itself.
    bool transfer_room_currency_and_limited_items(std::uint32_t sourceRoom, std::uint32_t mapNumber,
                                                  std::uint32_t destinationRoom, RoomItemCleanupRuntime &runtime,
                                                  RecordDatabase &owners, ItemOwnerRuntime &ownerRuntime,
                                                  ItemDisposalState &disposal, RoomItemPlacement &placement)
    {
        auto *source = runtime.get_room_data(sourceRoom, mapNumber);
        auto *destination = runtime.get_room_data(destinationRoom, mapNumber);
        if (!source || !destination)
        {
            return false;
        }

        destination->copperAt544 += source->copperAt544;
        destination->silverAt540 += source->silverAt540;
        destination->goldAt53C += source->goldAt53C;
        destination->platinumAt538 += source->platinumAt538;
        destination->runicAt534 += source->runicAt534;
        destination->hiddenCopperAt558 += source->hiddenCopperAt558;
        destination->hiddenSilverAt554 += source->hiddenSilverAt554;
        destination->hiddenGoldAt550 += source->hiddenGoldAt550;
        destination->hiddenPlatinumAt54C += source->hiddenPlatinumAt54C;
        destination->hiddenRunicAt548 += source->hiddenRunicAt548;

        source->copperAt544 = source->silverAt540 = source->goldAt53C = 0;
        source->platinumAt538 = source->runicAt534 = 0;
        source->hiddenCopperAt558 = source->hiddenSilverAt554 = 0;
        source->hiddenGoldAt550 = source->hiddenPlatinumAt54C = 0;
        source->hiddenRunicAt548 = 0;

        for (std::size_t slot = 0; slot < 17; ++slot)
        {
            const auto id = source->visibleItemIdsAt470[slot];
            if (id == 0)
            {
                continue;
            }
            auto *item = runtime.getItemForUpdate(id);
            if (!item || item->visibilityAt39E == 0)
            {
                continue;
            }
            const int copies = static_cast<int>(source->visibleItemDuplicatesAt574[slot]) + 1;
            for (int copy = 0; copy < copies; ++copy)
            {
                runtime.removeLogicalFromRoom(item, mapNumber, sourceRoom, owners, ownerRuntime);
                runtime.disposeOfItemInRoom(destinationRoom, mapNumber, id, source->visibleItemUsesAt4B4[slot],
                                            disposal, placement);
            }
            source->dirty = 1;
            source->visibleItemIdsAt470[slot] = 0;
            source->visibleItemUsesAt4B4[slot] = -1;
            source->visibleItemDuplicatesAt574[slot] = 0;
        }
        for (std::size_t slot = 0; slot < 15; ++slot)
        {
            const auto id = source->hiddenItemIdsAt4D8[slot];
            if (id == 0)
            {
                continue;
            }
            auto *item = runtime.getItemForUpdate(id);
            if (!item || item->visibilityAt39E == 0)
            {
                continue;
            }
            const int copies = static_cast<int>(source->hiddenItemDuplicatesAt596[slot]) + 1;
            for (int copy = 0; copy < copies; ++copy)
            {
                runtime.removeLogicalFromRoom(item, mapNumber, sourceRoom, owners, ownerRuntime);
                runtime.disposeOfItemInRoom(destinationRoom, mapNumber, id, source->hiddenItemUsesAt514[slot], disposal,
                                            placement);
            }
            source->dirty = 1;
            source->hiddenItemIdsAt4D8[slot] = 0;
            source->hiddenItemUsesAt514[slot] = -1;
            source->hiddenItemDuplicatesAt596[slot] = 0;
        }
        return true;
    }

} // namespace wccmmud
