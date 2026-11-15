#pragma once

#include "item_owner_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    class RoomItemPlacement
    {
        public:
            virtual ~RoomItemPlacement() = default;
            // Returns -1 when that visible/hidden item area has no available slot.
            virtual int addItemToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden,
                                      std::int32_t uses) = 0;
    };

    class RoomItemRuntime : public ItemOwnerRuntime
    {
        public:
            virtual bool currentUserIsSysop() const = 0;
    };

    struct ItemDisposalState
    {
            std::int32_t recursionDepth = 0; // DLL 0047d7d0
    };

    int add_item_to_room(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden, std::int32_t uses,
                         RoomRecords &rooms, ItemRecords &items, RecordDatabase &database, ItemOwnerRuntime &runtime);

    ItemRecord *remove_item_from_room(std::uint32_t room, std::uint32_t map, const char *query, std::uint8_t *wasHidden,
                                      std::int32_t *uses, RoomRecords &rooms, ItemRecords &items,
                                      RecordDatabase &database, RoomItemRuntime &runtime);

    bool dispose_of_item_in_room(std::uint32_t room, std::uint32_t map, std::uint32_t item, std::int32_t uses,
                                 ItemDisposalState &state, RoomRecords &rooms, RoomItemPlacement &placement);

    bool dispose_of_item_in_trail(std::uint32_t item, std::int32_t uses, const PlayerRecord *player, RoomRecords &rooms,
                                  RoomItemPlacement &placement);

} // namespace wccmmud
