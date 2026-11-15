#include "limited_item_refresh.hpp"
#include "diagnostic_methods.hpp"

#include <cstring>
#include <cstdio>
#include <string>
#include <vector>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto sysopPrompt = "\r\x1b[1;30m[\x1b[0mMAJORMUD Sysop\x1b[1;30m]\x1b[0m: ";

        std::int32_t signed_refresh_dword(std::uint32_t bits)
        {
            std::int32_t result;
            std::memcpy(&result, &bits, sizeof result);
            return result;
        }

        bool owner_matches_room(const ItemOwnerRecord &owner, const ItemRecord &item, const RoomRecord &room)
        {
            return owner.itemNumber == item.number && owner.ownerType == ItemOwnerType::room &&
                   owner.roomNumber == room.roomNumber && owner.mapNumber == room.mapNumber;
        }

        void insert_room_owner(ItemRecord &item, const RoomRecord &room, LimitedItemRefreshState &state,
                               RecordDatabase &database)
        {
            item.dirtyAt3E0 = 1;
            ++item.logicalOwnerCountAt2F0;
            const auto owner = [&] { return static_cast<ItemOwnerRecord *>(state.scratchAt48BE60); };
            std::memset(owner(), 0, sizeof(ItemOwnerRecord));
            const bool haveLast = database.dfaAcqLock(owner(), sizeof(ItemOwnerRecord), nullptr, 0, 0, 0x0d, 0);
            owner()->number = haveLast ? owner()->number + 1 : 1;
            owner()->itemNumber = item.number;
            owner()->ownerType = ItemOwnerType::room;
            owner()->mapNumber = room.mapNumber;
            owner()->roomNumber = room.roomNumber;
            database.dfaInsertDup(owner(), sizeof(ItemOwnerRecord));
        }

        bool room_owner_exists(const ItemRecord &item, const RoomRecord &room, LimitedItemRefreshState &state,
                               RecordDatabase &database)
        {
            const auto owner = [&] { return static_cast<ItemOwnerRecord *>(state.scratchAt48BE60); };
            bool found = database.dfaStepLock(owner(), sizeof(ItemOwnerRecord), 0x21, 0);
            while (found)
            {
                if (owner_matches_room(*owner(), item, room))
                {
                    return true;
                }
                found = database.dfaStepLock(owner(), sizeof(ItemOwnerRecord), 0x18, 0);
            }
            return false;
        }

        bool user_owner_exists(const ItemRecord &item, const PlayerRecord &player, LimitedItemRefreshState &state,
                               RecordDatabase &database, TextPrimitives &text)
        {
            const auto owner = [&] { return static_cast<ItemOwnerRecord *>(state.scratchAt48BE60); };
            bool found = database.dfaStepLock(owner(), sizeof(ItemOwnerRecord), 0x21, 0);
            while (found)
            {
                if (owner()->itemNumber == item.number && owner()->ownerType == ItemOwnerType::user &&
                    text.sameas(owner()->userName, player.bbsName) != 0)
                {
                    return true;
                }
                found = database.dfaStepLock(owner(), sizeof(ItemOwnerRecord), 0x18, 0);
            }
            return false;
        }

        void insert_user_owner(ItemRecord &item, const PlayerRecord &player, LimitedItemRefreshState &state,
                               RecordDatabase &database)
        {
            item.dirtyAt3E0 = 1;
            ++item.logicalOwnerCountAt2F0;
            const auto owner = [&] { return static_cast<ItemOwnerRecord *>(state.scratchAt48BE60); };
            std::memset(owner(), 0, sizeof(ItemOwnerRecord));
            const bool haveLast = database.dfaAcqLock(owner(), sizeof(ItemOwnerRecord), nullptr, 0, 0, 0x0d, 0);
            owner()->number = haveLast ? owner()->number + 1 : 1;
            owner()->itemNumber = item.number;
            owner()->ownerType = ItemOwnerType::user;
            std::strcpy(owner()->userName, player.bbsName);
            database.dfaInsertDup(owner(), sizeof(ItemOwnerRecord));
        }

        void begin_owner_rebuild(LimitedItemRefreshState &state, LimitedItemReconcileRuntime &runtime)
        {
            state.roomNumberCursor = 1;
            state.mapNumberCursor = 1;
            state.activeMonsterCursor = 1;
            state.userAccountCursor[0] = '\0'; // Native strcpy of the empty literal.
            state.stage = LimitedSearchStage::activeMonsters;
            state.maximumActiveMonsterIndex = runtime.lastActiveMonsterNumber();
        }

        bool continue_item_search(const ItemRecord &item, LimitedSearchStage stage, LimitedItemRefreshRuntime &runtime)
        {
            switch (stage)
            {
            case LimitedSearchStage::activeMonsters:
                return runtime.refreshSearchActive(item);
            case LimitedSearchStage::users:
                return runtime.refreshSearchUsers(item);
            case LimitedSearchStage::rooms:
                return runtime.refreshSearchRooms(item);
            default:
                return runtime.refreshSearchNone(item);
            }
        }

        bool passes_owner_filter(const LimitedItemOwnerNode &owner, LimitedItemListRuntime &runtime)
        {
            // Preserve native reloads, redundant comparisons and stale margv slots.
            return runtime.argumentCount() == 3 ||
                   (runtime.argumentCount() == 4 && owner.ownerType == ItemOwnerType::room &&
                    (runtime.sameto(runtime.argument(3), "map") != 0 ||
                     runtime.sameto(runtime.argument(3), "gang") != 0)) ||
                   (owner.ownerType == ItemOwnerType::user && runtime.sameto(runtime.argument(3), "user") != 0) ||
                   (owner.ownerType == ItemOwnerType::monster && runtime.sameto(runtime.argument(3), "monster") != 0) ||
                   (runtime.argumentCount() == 5 && owner.ownerType == ItemOwnerType::room &&
                    (runtime.sameto(runtime.argument(3), "gang") != 0 ||
                     (runtime.sameto(runtime.argument(3), "map") != 0 &&
                      runtime.atol(runtime.argument(4)) == signed_refresh_dword(owner.mapNumber)))) ||
                   (owner.ownerType == ItemOwnerType::user && runtime.sameto(runtime.argument(3), "user") != 0 &&
                    runtime.sameto(runtime.argument(4), owner.userName) != 0) ||
                   (runtime.sameto(runtime.argument(3), "name") != 0 &&
                    runtime.sameto(runtime.argument(4), owner.itemName) != 0);
        }

    } // namespace

    // 00434f74. Initial allocation doubles as first row/head/tail. Preserve its
    // self-link and dangling-head defects; no invented traversal cap belongs here.
    void display_new_list_of_limited_items(LimitedItemListRuntime &runtime)
    {
        auto allocate = [&]
        {
            auto *node = runtime.allocateOwnerNode(0x74);
            if (!node)
            {
                runtime.shocst("MajorMud - Warning", "Unable to create Item Owner Node");
            }
            node->next = nullptr;
            return node;
        };
        auto *node = allocate();
        auto *head = node;
        auto *tail = node;
        runtime.dfaSetBlk(RecordTable::itemOwner);
        ItemOwnerRecord owner;
        bool found = runtime.dfaStepLock(&owner, sizeof owner, 0x21, 0);
        while (found)
        {
            // Native uses row NUMBER (+0), not itemNumber (+4).
            node->itemNumber = owner.number;
            node->ownerType = owner.ownerType;
            node->mapNumber = owner.mapNumber;
            node->roomNumber = owner.roomNumber;
            node->monsterNumber = owner.monsterNumber;
            std::strcpy(node->userName, owner.userName);
            runtime.dfaSetBlk(RecordTable::item);
            ItemRecord item;
            const bool haveItem =
                runtime.dfaAcqLock(&item, sizeof item, &node->itemNumber, sizeof node->itemNumber, 0, 5, 0);
            if (!haveItem)
            {
                runtime.freeOwnerNode(node);
                runtime.dfaRstBlk();
            }
            else
            {
                std::strcpy(node->itemName, item.name);
                runtime.dfaRstBlk();
                if (node->ownerType == ItemOwnerType::monster && node->monsterNumber != 0)
                {
                    runtime.dfaSetBlk(RecordTable::monster);
                    MonsterRecord monster;
                    const bool haveMonster = runtime.dfaAcqLock(&monster, sizeof monster, &node->monsterNumber,
                                                                sizeof node->monsterNumber, 0, 5, 0);
                    std::strcpy(node->monsterName, haveMonster ? monster.name : "Unknown Monster");
                    runtime.dfaRstBlk();
                }
                if (std::strcmp(node->itemName, head->itemName) <= 0)
                {
                    node->next = head;
                    head = node;
                }
                else if (std::strcmp(node->itemName, tail->itemName) >= 0)
                {
                    tail->next = node;
                    tail = tail->next;
                }
                else
                {
                    auto *previous = head;
                    auto *next = previous->next;
                    while (std::strcmp(node->itemName, next->itemName) >= 0 && next->next)
                    {
                        previous = previous->next;
                        next = next->next;
                    }
                    node->next = next;
                    previous->next = node;
                }
            }
            found = runtime.dfaStepLock(&owner, sizeof owner, 0x18, 0);
            if (found)
            {
                node = allocate();
            }
        }
        runtime.dfaRstBlk();
        for (auto *entry = head; entry; entry = entry->next)
        {
            if (!passes_owner_filter(*entry, runtime))
            {
                continue;
            }
            char buffer[100];
            if (entry->ownerType == ItemOwnerType::room)
            {
                runtime.dfaSetBlk(RecordTable::room);
                const auto *room = runtime.get_room_data(entry->roomNumber, entry->mapNumber);
                runtime.dfaRstBlk();
                if (room->gangShopKeyAbilityValueAt46E == 0)
                {
                    std::sprintf(buffer, "Item %s Map %u Room %u", entry->itemName,
                                 static_cast<unsigned>(entry->mapNumber), static_cast<unsigned>(entry->roomNumber));
                }
                else
                {
                    const std::string house(runtime.gangHouseName(room->gangShopKeyAbilityValueAt46E));
                    std::sprintf(buffer, "Item %s Map %u Room %u (%s)", entry->itemName,
                                 static_cast<unsigned>(entry->mapNumber), static_cast<unsigned>(entry->roomNumber),
                                 house.c_str());
                }
                const bool display =
                    runtime.argumentCount() == 3 ||
                    (entry->ownerType == ItemOwnerType::room && runtime.argumentCount() == 4 &&
                     (runtime.sameto(runtime.argument(3), "map") != 0 ||
                      (runtime.sameto(runtime.argument(3), "gang") != 0 && room->gangShopKeyAbilityValueAt46E != 0))) ||
                    (runtime.argumentCount() == 5 &&
                     ((runtime.sameto(runtime.argument(3), "map") != 0 &&
                       runtime.atol(runtime.argument(4)) == signed_refresh_dword(entry->mapNumber)) ||
                      (runtime.sameto(runtime.argument(3), "gang") != 0 && room->gangShopKeyAbilityValueAt46E != 0 &&
                       runtime.sameto(runtime.argument(4),
                                      std::string(runtime.gangHouseName(room->gangShopKeyAbilityValueAt46E)).c_str()) !=
                           0)));
                if (display)
                {
                    send_output_line(buffer, runtime);
                }
            }
            else if (entry->ownerType == ItemOwnerType::user)
            {
                std::sprintf(buffer, "Item %s User %s", entry->itemName, entry->userName);
                send_output_line(buffer, runtime);
            }
            else if (entry->ownerType == ItemOwnerType::monster)
            {
                std::sprintf(buffer, "Item %s Monster %u (%s)", entry->itemName,
                             static_cast<unsigned>(entry->monsterNumber), entry->monsterName);
                send_output_line(buffer, runtime);
            }
        }
        runtime.append("\r");
        runtime.tell_user(runtime.currentUser());
        while (head)
        {
            auto *old = head;
            head = head->next;
            runtime.freeOwnerNode(old);
        }
    }

    // 0045f743.
    void begin_refreshing_limited_items(char mode, LimitedItemRefreshState &state, LimitedItemRefreshRuntime &runtime)
    {
        runtime.setCurrentUserSubstate(0x0f);
        runtime.append(clearWhite);
        runtime.append("We highly recommend running the fast-offline recovery instead of using this routine.\r");
        runtime.append("Reindexing Limited Items:  ");
        runtime.tell_user(runtime.currentUser());

        state.modeAt19 = (mode == 'F' || mode == 'f') ? 0 : 1;
        state.lastItem = runtime.getLastItemNumber();
        state.currentItem = 1;
        state.stage = LimitedSearchStage::none;
        runtime.beginRefreshPolling(runtime.currentUser());
    }

    // 0045f63b.
    void refresh_items_polling_routine(LimitedItemRefreshState &state, LimitedItemRefreshRuntime &runtime)
    {
        if (state.currentItem > state.lastItem)
        {
            runtime.append("\bDone Reindexing Items\r");
            runtime.stopPolling(runtime.currentUser());
            runtime.append(sysopPrompt);
            runtime.append(clearWhite);
            runtime.tell_user(runtime.currentUser());
            runtime.setCurrentUserSubstate(0x0b);
            state.lastItem = 0;
            state.currentItem = 0;
            if (state.scratchAt48BE60)
            {
                runtime.freeRefreshScratch(state.scratchAt48BE60);
                // Native clears the shared pointer after galfree, even when that
                // callback changed it. Counter mutations by free are retained.
                state.scratchAt48BE60 = nullptr;
            }
            return;
        }

        runtime.prfWaitCycle();
        runtime.tell_user(runtime.currentUser());
        const auto *item = runtime.get_item_data(state.currentItem);
        if (item && item->gameLimit != 0 && continue_item_search(*item, state.stage, runtime))
        {
            return;
        }
        ++state.currentItem;
    }

    // 0045e9ad. Inspect one active-monster buffer slot per call. Repeated copies
    // of an item on the same monster still create only one logical owner row.
    bool refresh_search_active(ItemRecord *item, LimitedItemRefreshState &state, MonsterRecords &monsters,
                               RecordDatabase &database, LimitedItemRefreshMemory &memory)
    {
        if (!state.scratchAt48BE60)
        {
            state.scratchAt48BE60 = memory.allocateZeroedRefreshScratch(0x48);
        }
        if (!state.scratchAt48BE60 || !item)
        {
            return false;
        }
        const auto owner = [&] { return static_cast<ItemOwnerRecord *>(state.scratchAt48BE60); };
        if (state.activeMonsterCursor >= state.maximumActiveMonsterIndex)
        {
            state.stage = LimitedSearchStage::rooms;
            state.missingMapRuns = 0;
            state.missingRoomRuns = 0;
            state.foundRoomOnMap = 0;
            state.countedMissingMap = 0;
            return true;
        }

        const auto *monster = monsters.get_monster_data(state.activeMonsterCursor);
        if (monster)
        {
            for (const auto equippedItem : monster->equipmentAtB4)
            {
                if (equippedItem != item->number)
                {
                    continue;
                }

                bool alreadyIndexed = false;
                database.dfaSetBlk(RecordTable::itemOwner);
                bool found = database.dfaStepLock(owner(), sizeof(ItemOwnerRecord), 0x21, 0);
                while (found)
                {
                    if (owner()->itemNumber == item->number && owner()->ownerType == ItemOwnerType::monster &&
                        owner()->monsterNumber == monster->number)
                    {
                        alreadyIndexed = true;
                        break;
                    }
                    found = database.dfaStepLock(owner(), sizeof(ItemOwnerRecord), 0x18, 0);
                }

                if (!alreadyIndexed)
                {
                    item->dirtyAt3E0 = 1;
                    ++item->logicalOwnerCountAt2F0;
                    std::memset(owner(), 0, sizeof(ItemOwnerRecord));
                    const bool haveLast = database.dfaAcqLock(owner(), sizeof(ItemOwnerRecord), nullptr, 0, 0, 0x0d, 0);
                    owner()->number = haveLast ? owner()->number + 1 : 1;
                    owner()->itemNumber = item->number;
                    owner()->ownerType = ItemOwnerType::monster;
                    owner()->monsterNumber = monster->number;
                    database.dfaInsertDup(owner(), sizeof(ItemOwnerRecord));
                }
                database.dfaRstBlk();
            }
        }
        ++state.activeMonsterCursor;
        return true;
    }

    // 0045eb24. Sparse map and room numbers are exhausted after one hundred
    // consecutive misses. One room coordinate is processed per call.
    bool refresh_search_rooms(ItemRecord *item, LimitedItemRefreshState &state, RoomRecords &rooms, ShopRecords &shops,
                              RecordDatabase &database, LimitedItemRefreshMemory &memory)
    {
        if (!state.scratchAt48BE60)
        {
            state.scratchAt48BE60 = memory.allocateZeroedRefreshScratch(0x48);
        }
        if (!state.scratchAt48BE60 || !item)
        {
            return false;
        }
        const auto owner = [&] { return static_cast<ItemOwnerRecord *>(state.scratchAt48BE60); };
        if (signed_refresh_dword(state.missingMapRuns) >= 100 || state.mapNumberCursor >= 0x80000000u)
        {
            state.stage = LimitedSearchStage::users;
            return true;
        }
        if (signed_refresh_dword(state.missingRoomRuns) >= 100 || state.roomNumberCursor >= 0x80000000u)
        {
            state.missingRoomRuns = 0;
            state.foundRoomOnMap = 0;
            state.countedMissingMap = 0;
            state.roomNumberCursor = 1;
            ++state.mapNumberCursor;
            return true;
        }

        auto *room = rooms.get_room_data(state.roomNumberCursor, state.mapNumberCursor);
        if (!room)
        {
            ++state.missingRoomRuns;
            if (state.foundRoomOnMap == 0 && state.countedMissingMap == 0)
            {
                ++state.missingMapRuns;
                state.countedMissingMap = 1;
            }
            ++state.roomNumberCursor;
            return true;
        }

        state.foundRoomOnMap = 1;
        auto ensureOneOwner = [&]
        {
            database.dfaSetBlk(RecordTable::itemOwner);
            if (!room_owner_exists(*item, *room, state, database))
            {
                insert_room_owner(*item, *room, state, database);
            }
            database.dfaRstBlk();
        };

        if (room->shopIdAt440 != 0)
        {
            auto *shop = shops.get_shop_data(room->shopIdAt440);
            if (shop)
            {
                for (std::size_t slot = 0; slot < 20; ++slot)
                {
                    if (shop->itemIds[slot] != item->number)
                    {
                        continue;
                    }
                    std::uint8_t indexed = 0;
                    database.dfaSetBlk(RecordTable::itemOwner);
                    bool found = database.dfaStepLock(owner(), sizeof(ItemOwnerRecord), 0x21, 0);
                    while (found)
                    {
                        if (owner_matches_room(*owner(), *item, *room))
                        {
                            ++indexed;
                        }
                        if (shop->currentStock[slot] <= indexed)
                        {
                            break;
                        }
                        found = database.dfaStepLock(owner(), sizeof(ItemOwnerRecord), 0x18, 0);
                    }
                    while (static_cast<std::uint16_t>(indexed) < shop->currentStock[slot])
                    {
                        ++indexed;
                        insert_room_owner(*item, *room, state, database);
                    }
                    database.dfaRstBlk();
                }
            }
        }

        for (const auto floorItem : room->visibleItemIdsAt470)
        {
            if (floorItem == item->number)
            {
                ensureOneOwner();
            }
        }
        for (const auto floorItem : room->hiddenItemIdsAt4D8)
        {
            if (floorItem == item->number)
            {
                ensureOneOwner();
            }
        }

        ++state.roomNumberCursor;
        return true;
    }

    // 0045ef5e. Reads one disk player after the saved account cursor. If that
    // character is online, its active record is saved and then used for the scan.
    bool refresh_search_users(ItemRecord *item, LimitedItemRefreshState &state, RecordDatabase &database,
                              LimitedItemUserRuntime &runtime, LimitedItemRefreshMemory &memory)
    {
        if (!state.scratchAt48BE60)
        {
            state.scratchAt48BE60 = memory.allocateZeroedRefreshScratch(0x48);
        }
        if (!state.scratchAt48BE60 || !item)
        {
            return false;
        }
        database.dfaSetBlk(RecordTable::player);
        const bool foundPlayer =
            database.dfaAcqLock(nullptr, 0, state.userAccountCursor.data(), state.userAccountCursor.size(), 0, 8, 0);
        if (!foundPlayer)
        {
            state.stage = LimitedSearchStage::none;
            database.dfaRstBlk();
            return false;
        }

        PlayerRecord *player = runtime.currentPlayerRecordBuffer();
        if (!player)
        {
            state.stage = LimitedSearchStage::none;
            database.dfaRstBlk();
            return false;
        }
        std::strncpy(state.userAccountCursor.data(), player->bbsName, state.userAccountCursor.size() - 1);
        state.userAccountCursor.back() = '\0';
        const int activeUser = runtime.findActiveUserExact(player->name);
        if (activeUser >= 0)
        {
            runtime.savePlayer(activeUser);
            player = runtime.get_player(activeUser);
        }

        if (player)
        {
            auto ensureUserOwner = [&]
            {
                database.dfaSetBlk(RecordTable::itemOwner);
                if (!user_owner_exists(*item, *player, state, database, runtime))
                {
                    insert_user_owner(*item, *player, state, database);
                }
                database.dfaRstBlk();
            };
            for (const auto inventoryItem : player->inventoryItems)
            {
                if (inventoryItem == item->number)
                {
                    ensureUserOwner();
                }
            }
            for (const auto keyItem : player->keyItems)
            {
                if (keyItem == item->number)
                {
                    ensureUserOwner();
                }
            }
        }

        database.dfaRstBlk();
        return true;
    }

    // 0045f238. Validate every owner row for this item. One stale row is deleted
    // per call so that the next poll restarts against stable Btrieve cursors.
    bool refresh_search_none(ItemRecord *item, LimitedItemRefreshState &state, RoomRecords &rooms, ShopRecords &shops,
                             MonsterRecords &monsters, RecordDatabase &database, LimitedItemReconcileRuntime &runtime,
                             LimitedItemReconcileMemory &memory)
    {
        if (!state.scratchAt48BE60)
        {
            state.scratchAt48BE60 = memory.allocateZeroedRefreshScratch(0x48);
        }
        if (!state.scratchAt48BE60 || !item)
        {
            return false;
        }
        const auto owner = [&] { return static_cast<ItemOwnerRecord *>(state.scratchAt48BE60); };
        if (runtime.refreshDebugEnabled())
        {
            char heading[96]{};
            std::snprintf(heading, sizeof heading, "\b%s (%d) ", item->name,
                          static_cast<int>(static_cast<std::uint16_t>(item->gameLimit)));
            runtime.append(heading);
        }

        std::uint32_t physicalCount = 0;
        database.dfaSetBlk(RecordTable::itemOwner);
        bool found = database.dfaStepLock(owner(), sizeof(ItemOwnerRecord), 0x21, 0);
        while (found)
        {
            const auto absolutePosition = database.dfaAbs();
            if (owner()->itemNumber == item->number)
            {
                bool physicallyPresent = false;
                switch (owner()->ownerType)
                {
                case ItemOwnerType::room:
                {
                    auto *room = rooms.get_room_data(owner()->roomNumber, owner()->mapNumber);
                    if (room)
                    {
                        for (std::size_t slot = 0; slot < 17; ++slot)
                        {
                            if (room->visibleItemIdsAt470[slot] != owner()->itemNumber)
                            {
                                continue;
                            }
                            physicallyPresent = true;
                            physicalCount += static_cast<std::uint32_t>(1 + room->visibleItemDuplicatesAt574[slot]);
                        }
                        for (std::size_t slot = 0; slot < 15; ++slot)
                        {
                            if (room->hiddenItemIdsAt4D8[slot] != owner()->itemNumber)
                            {
                                continue;
                            }
                            physicallyPresent = true;
                            physicalCount += static_cast<std::uint32_t>(1 + room->hiddenItemDuplicatesAt596[slot]);
                        }
                        if (room->shopIdAt440 != 0)
                        {
                            auto *shop = shops.get_shop_data(room->shopIdAt440);
                            if (shop)
                            {
                                for (std::size_t slot = 0; !physicallyPresent && slot < 20; ++slot)
                                {
                                    if (shop->itemIds[slot] != owner()->itemNumber || shop->currentStock[slot] == 0)
                                    {
                                        continue;
                                    }
                                    physicallyPresent = true;
                                    physicalCount += shop->currentStock[slot];
                                }
                            }
                        }
                    }
                    break;
                }
                case ItemOwnerType::user:
                {
                    owner()->userName[29] = '\0';
                    const int activeUser = runtime.activeUserFromAccount(owner()->userName);
                    if (activeUser >= 0)
                    {
                        runtime.savePlayer(activeUser);
                    }
                    auto *player =
                        static_cast<PlayerRecord *>(memory.allocateZeroedRefreshScratch(sizeof(PlayerRecord)));
                    if (player)
                    {
                        database.dfaSetBlk(RecordTable::player);
                        const bool loaded = database.dfaAcqLock(player, sizeof(PlayerRecord), owner()->userName,
                                                                sizeof player->bbsName, 0, 5, 0);
                        if (loaded)
                        {
                            for (const auto inventoryItem : player->inventoryItems)
                            {
                                if (inventoryItem != owner()->itemNumber)
                                {
                                    continue;
                                }
                                physicallyPresent = true;
                                ++physicalCount;
                            }
                            for (const auto keyItem : player->keyItems)
                            {
                                if (keyItem != owner()->itemNumber)
                                {
                                    continue;
                                }
                                physicallyPresent = true;
                                ++physicalCount;
                            }
                        }
                        database.dfaRstBlk();
                        memory.freeRefreshRecord(player);
                    }
                    break;
                }
                case ItemOwnerType::monster:
                {
                    const auto *monster = monsters.get_monster_data(owner()->monsterNumber);
                    if (monster)
                    {
                        for (const auto equippedItem : monster->equipmentAtB4)
                        {
                            if (equippedItem != owner()->itemNumber)
                            {
                                continue;
                            }
                            physicallyPresent = true;
                            ++physicalCount;
                        }
                    }
                    break;
                }
                default:
                    break;
                }

                if (!physicallyPresent)
                {
                    if (database.dfaAcqAbsLock(owner(), sizeof(ItemOwnerRecord), absolutePosition, 0, 0))
                    {
                        const auto lockedPosition = database.dfaAbs();
                        database.dfaGetAbsLock(owner(), lockedPosition, 0, 0);
                        database.dfaDelete();
                    }
                    database.dfaRstBlk();
                    return true;
                }
            }
            found = database.dfaStepLock(owner(), sizeof(ItemOwnerRecord), 0x18, 0);
        }
        database.dfaRstBlk();

        const auto signedPhysicalCount = signed_refresh_dword(physicalCount);
        if (runtime.refreshDebugEnabled())
        {
            char progress[96]{};
            std::snprintf(progress, sizeof progress, "%d\rReindexing Limited Items:  ", signedPhysicalCount);
            runtime.append(progress);
            runtime.tell_user(runtime.currentUser());
        }

        const auto logicalCount = static_cast<std::int32_t>(item->logicalOwnerCountAt2F0);
        if (signedPhysicalCount > logicalCount)
        {
            item->dirtyAt3E0 = 1;
            item->logicalOwnerCountAt2F0 = static_cast<std::uint16_t>(physicalCount);
        }
        else if (signedPhysicalCount < logicalCount)
        {
            item->dirtyAt3E0 = 1;
            item->logicalOwnerCountAt2F0 = static_cast<std::uint16_t>(physicalCount);
            begin_owner_rebuild(state, runtime);
            return true;
        }
        if (state.modeAt19 == 0)
        {
            begin_owner_rebuild(state, runtime);
            return true;
        }
        return false;
    }

} // namespace wccmmud
