#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"
#include "record_caches.hpp"

#include <cstdint>
#include <array>
#include <string_view>

namespace wccmmud
{

    enum class LimitedSearchStage : std::uint8_t
    {
        none = 0,
        activeMonsters = 1,
        users = 2,
        rooms = 3,
    };

    struct LimitedItemRefreshState
    {
            std::uint8_t modeAt19 = 1; // DLL 0048be19; F/f selects zero
            std::uint32_t lastItem = 0;
            std::uint32_t currentItem = 0;
            LimitedSearchStage stage = LimitedSearchStage::none;
            std::uint32_t activeMonsterCursor = 0;       // DLL 0048be38
            std::uint32_t maximumActiveMonsterIndex = 0; // DLL 0048be3c
            std::uint32_t roomNumberCursor = 1;          // DLL 0048be30
            std::uint32_t mapNumberCursor = 1;           // DLL 0048be34
            std::uint32_t missingMapRuns = 0;            // DLL 00499bd4
            std::uint32_t missingRoomRuns = 0;           // DLL 00499bd8
            std::uint32_t foundRoomOnMap = 0;            // DLL 00499bdc
            std::uint32_t countedMissingMap = 0;         // DLL 00499be0
            std::array<char, 30> userAccountCursor{};    // DLL 0048be40
            void *scratchAt48BE60 = nullptr;             // Shared 72-byte owner-record allocation.
    };

    class LimitedItemRefreshMemory
    {
        public:
            virtual ~LimitedItemRefreshMemory() = default;
            // alczer boundary. The adapter supplies a live, suitably aligned record;
            // do not initialize it again after callbacks have changed returned storage.
            // Native host allocation failure is fatal; a returning NULL is a separate
            // controlled boundary case, not a replacement host OOM policy.
            virtual void *allocateZeroedRefreshScratch(std::uint32_t bytes) = 0;
    };

    class LimitedItemReconcileMemory : public LimitedItemRefreshMemory
    {
        public:
            // The reconciliation root also owns a separate 2028-byte allocation per
            // user-owner row. Shared72 remains owned by the polling controller.
            virtual void freeRefreshRecord(void *record) = 0;
    };

    class LimitedItemUserRuntime : public PlayerRecords, public TextPrimitives
    {
        public:
            // Load the player block's current +0x8c buffer pointer after NULL-destination
            // dfaAcqLock. It may be NULL even when the acquisition returned success.
            virtual PlayerRecord *currentPlayerRecordBuffer() = 0;
            virtual int findActiveUserExact(const char *characterName) = 0;
            virtual void savePlayer(int user) = 0;
    };

    class LimitedItemReconcileRuntime : public BufferedGameOutput
    {
        public:
            virtual bool refreshDebugEnabled() const = 0;
            virtual int activeUserFromAccount(const char *accountName) = 0;
            virtual void savePlayer(int user) = 0;
            virtual std::uint32_t lastActiveMonsterNumber() = 0;
    };

    class LimitedItemRefreshRuntime : public BufferedGameOutput, public ItemRecords
    {
        public:
            // Resolve the then-current native usrptr, independently of currentUser().
            virtual void setCurrentUserSubstate(std::int32_t substate) = 0;
            virtual std::uint32_t getLastItemNumber() = 0;
            virtual void beginRefreshPolling(int user) = 0;
            virtual void stopPolling(int user) = 0;
            virtual void prfWaitCycle() = 0;
            virtual bool refreshSearchNone(const ItemRecord &item) = 0;
            virtual bool refreshSearchActive(const ItemRecord &item) = 0;
            virtual bool refreshSearchUsers(const ItemRecord &item) = 0;
            virtual bool refreshSearchRooms(const ItemRecord &item) = 0;
            virtual void freeRefreshScratch(void *scratch) = 0;
    };

    // The original node's first 112 bytes are data. Its final DWORD is a pointer;
    // keep a native C++ pointer here on both host architectures. The allocation
    // boundary still requests the original 116 bytes, not sizeof this host view.
    struct LimitedItemOwnerNode
    {
            char itemName[32];
            std::uint32_t itemNumber;
            ItemOwnerType ownerType;
            std::uint8_t reserved25[3];
            std::uint32_t mapNumber;
            std::uint32_t roomNumber;
            std::uint32_t monsterNumber;
            char userName[30];
            char monsterName[30];
            LimitedItemOwnerNode *next;
    };

    static_assert(offsetof(LimitedItemOwnerNode, next) == 0x70);

    class LimitedItemListRuntime : public BufferedGameOutput,
                                   public ItemRecords,
                                   public RoomRecords,
                                   public MonsterRecords,
                                   public RecordDatabase,
                                   public TextPrimitives
    {
        public:
            virtual LimitedItemOwnerNode *allocateOwnerNode(std::uint32_t nativeBytes) = 0;
            virtual void freeOwnerNode(LimitedItemOwnerNode *node) = 0;
            virtual std::int32_t argumentCount() const = 0;
            virtual const char *argument(std::int32_t index) const = 0;
            virtual std::int32_t atol(const char *text) const = 0;
            // Native off_4803B0 maps zero through ten to None and the ten gang houses.
            virtual std::string_view gangHouseName(std::uint16_t abilityValue) const = 0;
    };

    void begin_refreshing_limited_items(char mode, LimitedItemRefreshState &state, LimitedItemRefreshRuntime &runtime);
    void refresh_items_polling_routine(LimitedItemRefreshState &state, LimitedItemRefreshRuntime &runtime);
    void display_new_list_of_limited_items(LimitedItemListRuntime &runtime);

    bool refresh_search_active(ItemRecord *item, LimitedItemRefreshState &state, MonsterRecords &monsters,
                               RecordDatabase &database, LimitedItemRefreshMemory &memory);
    bool refresh_search_rooms(ItemRecord *item, LimitedItemRefreshState &state, RoomRecords &rooms, ShopRecords &shops,
                              RecordDatabase &database, LimitedItemRefreshMemory &memory);
    bool refresh_search_users(ItemRecord *item, LimitedItemRefreshState &state, RecordDatabase &database,
                              LimitedItemUserRuntime &runtime, LimitedItemRefreshMemory &memory);
    bool refresh_search_none(ItemRecord *item, LimitedItemRefreshState &state, RoomRecords &rooms, ShopRecords &shops,
                             MonsterRecords &monsters, RecordDatabase &database, LimitedItemReconcileRuntime &runtime,
                             LimitedItemReconcileMemory &memory);

} // namespace wccmmud
