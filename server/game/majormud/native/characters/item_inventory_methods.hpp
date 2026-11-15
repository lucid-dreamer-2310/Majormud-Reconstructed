#pragma once

#include "item_owner_methods.hpp"
#include "related_methods.hpp"
#include "inventory_search_count.hpp"

#include <cstdint>

namespace wccmmud
{

    class InventorySearchRuntime : public PlayerRecords,
                                   public ItemRecords,
                                   public SpellbookSearchPrimitives,
                                   public BufferedGameOutput
    {
        public:
            virtual bool searchDiagnosticsEnabled(int user) const = 0;
            virtual void reportMissingInventoryItem(int user, std::uint32_t itemNumber) = 0;
            virtual void reportInventorySearch(std::string_view line) = 0;
    };

    // 0046a19c. Returns a logical item record. Key-list hits do not change slot;
    // it remains 0xff unless an earlier inventory candidate set it.
    const ItemRecord *find_item_in_inventory(int user, char *query, std::int32_t *uses, int *matchedWords,
                                             std::uint8_t *slot, int *matchCount, std::uint32_t flags,
                                             MultipleOptions &options, InventorySearchRuntime &runtime);

    // Same native body with lazy frame-backed count state. Unknown is resolved
    // only after get_player and the ordinary output-pointer guards succeed.
    const ItemRecord *find_item_in_inventory(int user, char *query, std::int32_t *uses, int *matchedWords,
                                             std::uint8_t *slot, InventorySearchCount &matchCount, std::uint32_t flags,
                                             MultipleOptions &options, InventorySearchRuntime &runtime);

    bool add_item_to_inventory(int user, std::uint32_t itemNumber, std::int32_t uses, ItemRecord *suppliedItem,
                               PlayerRecords &players, ItemRecords &items, UserAbilities &abilities,
                               RecordDatabase &database, ItemOwnerRuntime &runtime, BufferedGameOutput &output);

    bool remove_item_from_inventory(int user, std::uint32_t itemNumber, std::int32_t *uses,
                                    PlayerRecord *suppliedPlayer, PlayerRecords &players, ItemRecords &items,
                                    RecordDatabase &database, ItemOwnerRuntime &runtime);

    void update_weight_carried(PlayerRecord &player, int user, PlayerRecords &players, ItemRecords &items,
                               UserAbilities &abilities, RecordDatabase &database);

    const ItemRecord *find_item_in_room(std::uint32_t roomNumber, std::uint32_t mapNumber, const char *query,
                                        bool &hiddenMatch, std::int32_t &uses, bool &revealedHidden,
                                        std::int32_t &matchCount, RoomRecords &rooms, ItemRecords &items,
                                        TextPrimitives &text, MultipleOptions &options, BufferedGameOutput &output);

    // The original clears hiddenMatch before checking the other output pointers.
    // A writable hiddenMatch is required: a native null pointer faults at 0046A8F6.
    const ItemRecord *find_item_in_room(std::uint32_t roomNumber, std::uint32_t mapNumber, const char *query,
                                        bool &hiddenMatch, std::int32_t *uses, bool *revealedHidden,
                                        std::int32_t *matchCount, RoomRecords &rooms, ItemRecords &items,
                                        TextPrimitives &text, MultipleOptions &options, BufferedGameOutput &output);

} // namespace wccmmud
