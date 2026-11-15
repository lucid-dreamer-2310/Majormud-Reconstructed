#include "item_trail_methods.hpp"

namespace wccmmud
{

    // 0041d0a1. Limited items enter the logical-owner ledger before the room's
    // physical slot is selected. A full slot area rolls that ledger entry back.
    int add_item_to_room(std::uint32_t roomNumber, std::uint32_t map, std::uint32_t itemNumber, bool hidden,
                         std::int32_t uses, RoomRecords &rooms, ItemRecords &items, RecordDatabase &database,
                         ItemOwnerRuntime &runtime)
    {
        auto *room = rooms.get_room_data(roomNumber, map);
        auto *item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
        if (!room || !item)
        {
            return -1;
        }
        if (!add_logical_to_room(item, map, roomNumber, database, runtime))
        {
            return -1;
        }

        int result = -1;
        if (!hidden)
        {
            for (std::size_t slot = 0; slot < 17; ++slot)
            {
                if (room->visibleItemIdsAt470[slot] != itemNumber || uses != -1)
                {
                    continue;
                }
                room->dirty = 1;
                ++room->visibleItemDuplicatesAt574[slot];
                result = static_cast<int>(slot);
                break;
            }
            for (std::size_t slot = 0; result == -1 && slot < 17; ++slot)
            {
                if (room->visibleItemIdsAt470[slot] != 0)
                {
                    continue;
                }
                room->dirty = 1;
                room->visibleItemIdsAt470[slot] = itemNumber;
                room->visibleItemUsesAt4B4[slot] = static_cast<std::int16_t>(uses);
                room->visibleItemDuplicatesAt574[slot] = 0;
                result = static_cast<int>(slot);
            }
        }
        else
        {
            for (std::size_t slot = 0; slot < 15; ++slot)
            {
                if (room->hiddenItemIdsAt4D8[slot] != itemNumber || uses != -1)
                {
                    continue;
                }
                room->dirty = 1;
                ++room->hiddenItemDuplicatesAt596[slot];
                result = static_cast<int>(slot);
                break;
            }
            for (std::size_t slot = 0; result == -1 && slot < 15; ++slot)
            {
                if (room->hiddenItemIdsAt4D8[slot] != 0)
                {
                    continue;
                }
                room->dirty = 1;
                room->hiddenItemIdsAt4D8[slot] = itemNumber;
                room->hiddenItemUsesAt514[slot] = static_cast<std::int16_t>(uses);
                room->hiddenItemDuplicatesAt596[slot] = 0;
                result = static_cast<int>(slot);
            }
        }

        if (result == -1)
        {
            remove_logical_from_room(item, map, roomNumber, database, runtime);
        }
        return result;
    }

    // 0041d1ff. Visible slots have a native ability-181 bypass which accepts the
    // item even when the name/visibility test failed. Hidden slots do not.
    ItemRecord *remove_item_from_room(std::uint32_t roomNumber, std::uint32_t map, const char *query,
                                      std::uint8_t *wasHidden, std::int32_t *uses, RoomRecords &rooms,
                                      ItemRecords &items, RecordDatabase &database, RoomItemRuntime &runtime)
    {
        auto *room = rooms.get_room_data(roomNumber, map);
        if (!room || !query || !wasHidden || !uses)
        {
            return nullptr;
        }
        *wasHidden = 0;

        for (std::size_t slot = 0; slot < 17; ++slot)
        {
            if (room->visibleItemIdsAt470[slot] == 0)
            {
                continue;
            }
            auto *item = const_cast<ItemRecord *>(items.get_item_data(room->visibleItemIdsAt470[slot]));
            const bool namedAndVisible = item && ljnsame(query, item->name, runtime) != 0 &&
                                         (item->visibilityAt39E != 0 || runtime.currentUserIsSysop());
            if (!namedAndVisible && !item_has_ability(0xb5, 0, item, items))
            {
                continue;
            }

            *uses = room->visibleItemUsesAt4B4[slot];
            room->dirty = 1;
            if (room->visibleItemDuplicatesAt574[slot] < 1)
            {
                room->visibleItemIdsAt470[slot] = 0;
                room->visibleItemUsesAt4B4[slot] = -1;
                room->visibleItemDuplicatesAt574[slot] = 0;
            }
            else
            {
                --room->visibleItemDuplicatesAt574[slot];
            }
            remove_logical_from_room(item, room->mapNumber, room->roomNumber, database, runtime);
            return item;
        }

        for (std::size_t slot = 0; slot < 15; ++slot)
        {
            if (room->hiddenItemIdsAt4D8[slot] == 0)
            {
                continue;
            }
            auto *item = const_cast<ItemRecord *>(items.get_item_data(room->hiddenItemIdsAt4D8[slot]));
            if (!item || ljnsame(query, item->name, runtime) == 0 ||
                (item->visibilityAt39E == 0 && !runtime.currentUserIsSysop()))
            {
                continue;
            }

            const std::uint32_t searchedBit = 1u << slot;
            if ((room->searchStateAt568 & searchedBit) == 0)
            {
                continue;
            }
            *wasHidden = 1;
            *uses = room->hiddenItemUsesAt514[slot];
            room->dirty = 1;
            if (room->hiddenItemDuplicatesAt596[slot] < 1)
            {
                room->hiddenItemIdsAt4D8[slot] = 0;
                room->hiddenItemUsesAt514[slot] = -1;
                room->hiddenItemDuplicatesAt596[slot] = 0;
                room->searchStateAt568 &= ~searchedBit;
            }
            else
            {
                --room->hiddenItemDuplicatesAt596[slot];
            }
            remove_logical_from_room(item, room->mapNumber, room->roomNumber, database, runtime);
            return item;
        }
        return nullptr;
    }

    // 0041989a. If the requested room is full, follow passable exits recursively
    // for at most six active levels. The duplicate visible insertion attempt is
    // present in this DLL's assembly and is intentionally retained.
    bool dispose_of_item_in_room(std::uint32_t roomNumber, std::uint32_t map, std::uint32_t item, std::int32_t uses,
                                 ItemDisposalState &state, RoomRecords &rooms, RoomItemPlacement &placement)
    {
        auto *room = rooms.get_room_data(roomNumber, map);
        if (!room || state.recursionDepth > 5)
        {
            return false;
        }
        ++state.recursionDepth;

        if (placement.addItemToRoom(roomNumber, map, item, false, uses) != -1 ||
            placement.addItemToRoom(roomNumber, map, item, false, uses) != -1)
        {
            --state.recursionDepth;
            return true;
        }

        for (std::size_t exit = 0; exit < 10; ++exit)
        {
            if (room->roomNumber != roomNumber || room->mapNumber != map)
            {
                room = rooms.get_room_data(roomNumber, map);
            }
            const auto destination = room->exitRooms[exit];
            const auto type = room->exitTypes[exit];
            if (destination == 0 || type == 12 || type == 8)
            {
                continue;
            }
            if (dispose_of_item_in_room(destination, map, item, uses, state, rooms, placement))
            {
                --state.recursionDepth;
                return true;
            }
        }

        --state.recursionDepth;
        return false;
    }

    // 004199aa.
    bool dispose_of_item_in_trail(std::uint32_t item, std::int32_t uses, const PlayerRecord *player, RoomRecords &rooms,
                                  RoomItemPlacement &placement)
    {
        if (!player)
        {
            return false;
        }
        for (std::size_t index = 0; index < 20; ++index)
        {
            const auto room = player->previousRooms[index];
            const auto map = player->previousMaps[index];
            if (!rooms.get_room_data(room, map))
            {
                continue;
            }
            if (placement.addItemToRoom(room, map, item, false, uses) != -1)
            {
                return true;
            }
            if (placement.addItemToRoom(room, map, item, true, uses) != -1)
            {
                return true;
            }
        }
        return false;
    }

} // namespace wccmmud
