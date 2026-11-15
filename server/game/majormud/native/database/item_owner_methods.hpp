#pragma once

#include "command_methods.hpp"
#include "record_caches.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    class ItemOwnerLog
    {
        public:
            virtual ~ItemOwnerLog() = default;
            virtual bool itemOwnerLoggingEnabled() const = 0;
            virtual void logItemOwner(std::string_view line) = 0;
    };

    class ItemOwnerRuntime : public ItemOwnerLog, public TextPrimitives
    {
    };

    void display_list_of_limited_items(ItemRecords &items, RecordDatabase &database, BufferedGameOutput &output);

    bool add_logical_to_user(ItemRecord *item, const char *userName, RecordDatabase &database, ItemOwnerLog &log);
    bool add_logical_to_room(ItemRecord *item, std::uint32_t map, std::uint32_t room, RecordDatabase &database,
                             ItemOwnerLog &log);
    bool add_logical_to_monster(ItemRecord *item, std::uint32_t monster, RecordDatabase &database, ItemOwnerLog &log);
    bool remove_logical_from_user(ItemRecord *item, const char *userName, RecordDatabase &database,
                                  ItemOwnerRuntime &runtime);
    bool remove_logical_from_room(ItemRecord *item, std::uint32_t map, std::uint32_t room, RecordDatabase &database,
                                  ItemOwnerRuntime &runtime);
    bool remove_logical_from_monster(ItemRecord *item, std::uint32_t monster, RecordDatabase &database,
                                     ItemOwnerRuntime &runtime);

} // namespace wccmmud
