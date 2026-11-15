#include "item_owner_methods.hpp"

#include <cstdio>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {

        std::string_view bounded(const char *value, std::size_t size)
        {
            std::size_t length = 0;
            while (length < size && value[length] != '\0')
            {
                ++length;
            }
            return {value, length};
        }

        bool can_add_owner(ItemRecord *item)
        {
            if (!item)
            {
                return false;
            }
            if (item->gameLimit == 0)
            {
                return true;
            }
            return item->logicalOwnerCountAt2F0 < static_cast<std::uint16_t>(item->gameLimit);
        }

        bool insert_owner(ItemRecord &item, ItemOwnerRecord &owner, RecordDatabase &database)
        {
            if (item.gameLimit == 0)
            {
                return true;
            }
            if (!can_add_owner(&item))
            {
                return false;
            }

            ItemOwnerRecord last{};
            database.dfaSetBlk(RecordTable::itemOwner);
            const bool found = database.dfaAcqLock(&last, sizeof last, nullptr, 0, 0, 0x0d, 0);
            owner.number = found ? last.number + 1 : 1;
            database.dfaInsertDup(&owner, sizeof owner); // native return is ignored
            database.dfaRstBlk();
            item.dirtyAt3E0 = 1;
            ++item.logicalOwnerCountAt2F0;
            return true;
        }

        template <typename Matches> void remove_first_owner(Matches matches, RecordDatabase &database)
        {
            ItemOwnerRecord owner{};
            database.dfaSetBlk(RecordTable::itemOwner);
            bool found = database.dfaStepLock(&owner, sizeof owner, 0x21, 0);
            int visited = 0;
            while (found)
            {
                ++visited;
                if (matches(owner))
                {
                    database.dfaDelete();
                    break;
                }
                if (visited >= 1000)
                {
                    break;
                }
                found = database.dfaStepLock(&owner, sizeof owner, 0x18, 0);
            }
            database.dfaRstBlk();
        }

        void decrement_owner_count(ItemRecord &item, std::string_view errorPrefix, RecordDatabase &database)
        {
            item.dirtyAt3E0 = 1;
            if (item.logicalOwnerCountAt2F0 != 0)
            {
                --item.logicalOwnerCountAt2F0;
                return;
            }
            char message[160]{};
            std::snprintf(message, sizeof message, "%.*s%s", static_cast<int>(errorPrefix.size()), errorPrefix.data(),
                          item.name);
            database.internal_error(message, -1);
        }

    } // namespace

    // 00434e45.
    void display_list_of_limited_items(ItemRecords &items, RecordDatabase &database, BufferedGameOutput &output)
    {
        database.dfaSetBlk(RecordTable::itemOwner);
        ItemOwnerRecord owner{};
        bool found = database.dfaStepLock(&owner, sizeof owner, 0x21, 0);
        int count = 0;
        while (found && count < 1000)
        {
            ++count;
            const auto *item = items.get_item_data(owner.itemNumber);
            if (!item)
            {
                output.append("No item error\r");
            }
            else
            {
                // One native prf per row: "Item %s Map %d Room %d\r", "Item %s User %s\r",
                // "Item %s Monster %d\r" or "Error\r".
                std::string line = "Item ";
                line += bounded(item->name, sizeof item->name);
                switch (owner.ownerType)
                {
                case ItemOwnerType::room:
                    line += " Map ";
                    line += std::to_string(static_cast<std::int32_t>(owner.mapNumber));
                    line += " Room ";
                    line += std::to_string(static_cast<std::int32_t>(owner.roomNumber));
                    line += "\r";
                    output.append(line);
                    break;
                case ItemOwnerType::user:
                    line += " User ";
                    line += bounded(owner.userName, sizeof owner.userName);
                    line += "\r";
                    output.append(line);
                    break;
                case ItemOwnerType::monster:
                    line += " Monster ";
                    line += std::to_string(static_cast<std::int32_t>(owner.monsterNumber));
                    line += "\r";
                    output.append(line);
                    break;
                default:
                    output.append("Error\r");
                    break;
                }
                if (count % 50 == 0)
                {
                    output.tell_user(output.currentUser());
                }
            }
            found = database.dfaStepLock(&owner, sizeof owner, 0x18, 0);
        }
        output.tell_user(output.currentUser());
        database.dfaRstBlk();
    }

    // 0044b60a.
    bool add_logical_to_user(ItemRecord *item, const char *userName, RecordDatabase &database, ItemOwnerLog &log)
    {
        if (!item || !userName || !can_add_owner(item))
        {
            return false;
        }
        if (item->gameLimit == 0)
        {
            return true;
        }
        ItemOwnerRecord owner{};
        owner.itemNumber = item->number;
        owner.ownerType = ItemOwnerType::user;
        std::strncpy(owner.userName, userName, sizeof owner.userName - 1);
        if (!insert_owner(*item, owner, database))
        {
            return false;
        }
        if (log.itemOwnerLoggingEnabled())
        {
            char line[160]{};
            std::snprintf(line, sizeof line, "Item %s added to user %s\r\n", item->name, userName);
            log.logItemOwner(line);
        }
        return true;
    }

    // 0044b6e0. Native argument order is item, map, room.
    bool add_logical_to_room(ItemRecord *item, std::uint32_t map, std::uint32_t room, RecordDatabase &database,
                             ItemOwnerLog &log)
    {
        if (!item || !can_add_owner(item))
        {
            return false;
        }
        if (item->gameLimit == 0)
        {
            return true;
        }
        ItemOwnerRecord owner{};
        owner.itemNumber = item->number;
        owner.ownerType = ItemOwnerType::room;
        owner.mapNumber = map;
        owner.roomNumber = room;
        if (!insert_owner(*item, owner, database))
        {
            return false;
        }
        if (log.itemOwnerLoggingEnabled())
        {
            char line[160]{};
            std::snprintf(line, sizeof line, "Item %s added to room %u map %u\r\n", item->name, room, map);
            log.logItemOwner(line);
        }
        return true;
    }

    // 0044b7b4.
    bool add_logical_to_monster(ItemRecord *item, std::uint32_t monster, RecordDatabase &database, ItemOwnerLog &log)
    {
        if (!item || !can_add_owner(item))
        {
            return false;
        }
        if (item->gameLimit == 0)
        {
            return true;
        }
        ItemOwnerRecord owner{};
        owner.itemNumber = item->number;
        owner.ownerType = ItemOwnerType::monster;
        owner.monsterNumber = monster;
        if (!insert_owner(*item, owner, database))
        {
            return false;
        }
        if (log.itemOwnerLoggingEnabled())
        {
            char line[160]{};
            std::snprintf(line, sizeof line, "Item %s added to monster %d\r\n", item->name,
                          static_cast<std::int32_t>(monster));
            log.logItemOwner(line);
        }
        return true;
    }

    // 0044b30c.
    bool remove_logical_from_user(ItemRecord *item, const char *userName, RecordDatabase &database,
                                  ItemOwnerRuntime &runtime)
    {
        if (!item || !userName)
        {
            return false;
        }
        if (item->gameLimit == 0)
        {
            return true;
        }
        remove_first_owner(
            [&](const ItemOwnerRecord &owner)
            {
                return owner.itemNumber == item->number && owner.ownerType == ItemOwnerType::user &&
                       runtime.sameas(owner.userName, userName) != 0;
            },
            database);
        if (runtime.itemOwnerLoggingEnabled())
        {
            char line[160]{};
            std::snprintf(line, sizeof line, "Item %s removed from user %s\r\n", item->name, userName);
            runtime.logItemOwner(line);
        }
        decrement_owner_count(*item, "remlogicaluseritem? ", database);
        return true;
    }

    // 0044b413. Native argument order is item, map, room.
    bool remove_logical_from_room(ItemRecord *item, std::uint32_t map, std::uint32_t room, RecordDatabase &database,
                                  ItemOwnerRuntime &runtime)
    {
        if (!item)
        {
            return false;
        }
        if (item->gameLimit == 0)
        {
            return true;
        }
        remove_first_owner(
            [&](const ItemOwnerRecord &owner)
            {
                return owner.itemNumber == item->number && owner.ownerType == ItemOwnerType::room &&
                       owner.mapNumber == map && owner.roomNumber == room;
            },
            database);
        decrement_owner_count(*item, "remlogicalroomitem? ", database);
        if (runtime.itemOwnerLoggingEnabled())
        {
            char line[160]{};
            std::snprintf(line, sizeof line, "Item %s removed from room %u map %u\r\n", item->name, room, map);
            runtime.logItemOwner(line);
        }
        return true;
    }

    // 0044b514.
    bool remove_logical_from_monster(ItemRecord *item, std::uint32_t monster, RecordDatabase &database,
                                     ItemOwnerRuntime &runtime)
    {
        if (!item)
        {
            return false;
        }
        if (item->gameLimit == 0)
        {
            return true;
        }
        remove_first_owner(
            [&](const ItemOwnerRecord &owner)
            {
                return owner.itemNumber == item->number && owner.ownerType == ItemOwnerType::monster &&
                       owner.monsterNumber == monster;
            },
            database);
        decrement_owner_count(*item, "remlogicalmonsteritem? ", database);
        if (runtime.itemOwnerLoggingEnabled())
        {
            char line[160]{};
            std::snprintf(line, sizeof line, "Item %s removed from monster %d\r\n", item->name,
                          static_cast<std::int32_t>(monster));
            runtime.logItemOwner(line);
        }
        return true;
    }

} // namespace wccmmud
