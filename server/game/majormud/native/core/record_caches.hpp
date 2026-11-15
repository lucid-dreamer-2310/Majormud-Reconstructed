#pragma once

#include "game_methods.hpp"
#include "native_cache_loop.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace wccmmud
{

    enum class RecordTable
    {
        item,
        spell,
        race,
        profession,
        shop,
        monster,
        knownMonster,
        room,
        bankbook,
        gang,
        player,
        itemOwner,
        message,
        textBlock,
        action
    };

    // Boundary to the original dfa* Btrieve wrapper. These methods operate on
    // complete logical records; no physical DAT-file parsing is attempted here.
    // Booleans represent the original AX != 0 success convention. Implementations
    // must preserve the selected-block stack and may modify a load buffer on failure.
    class RecordDatabase
    {
        public:
            virtual ~RecordDatabase() = default;
            virtual void dfaSetBlk(RecordTable table) = 0;
            virtual void dfaRstBlk() = 0;
            virtual bool dfaQuery(const void *key, std::size_t keyBytes, int keyNumber, int operation) = 0;
            virtual bool dfaQueryNextPosition(int operation) = 0;
            virtual bool dfaStepLock(void *record, std::size_t recordBytes, int operation, int lock) = 0;
            virtual bool dfaAcqLock(void *record, std::size_t recordBytes, const void *key, std::size_t keyBytes,
                                    int keyNumber, int operation, int lock) = 0;
            // WG dfaAbs takes no arguments. Key/lock pushes before this call in the
            // DLL belong to the following dfaGetAbsLock/dfaAcqAbsLock call.
            virtual std::uint32_t dfaAbs() = 0;
            virtual bool dfaAcqAbsLock(void *record, std::size_t recordBytes, std::uint32_t position, int keyNumber,
                                       int lock) = 0;
            virtual void dfaGetAbsLock(void *record, std::uint32_t position, int keyNumber, int lock) = 0;
            virtual bool dfaUpdateDup(const void *record, std::size_t bytes) = 0;
            virtual bool dfaInsertDup(const void *record, std::size_t bytes) = 0;
            virtual bool dfaInsertVariable(const void *record, std::size_t bytes) = 0;
            virtual void dfaDelete() = 0;
            virtual void internal_error(std::string_view message, int user) = 0;
            virtual void shocst(std::string_view title, std::string_view message) = 0;
    };

    struct CacheStatistics
    {
            std::uint32_t occupied = 0;
            std::uint32_t hits = 0;
            std::uint32_t misses = 0;
    };

    struct CacheWriteStatistics
    {
            std::uint32_t attempts = 0; // shared DAT_00482014, not successful writes
    };

    namespace detail
    {
        // Common post-selection path in the native fixed-record cache saves. Each
        // caller preserves its own dirty-clear/selection order before entering here.
        inline void writeSelectedCacheRecord(RecordDatabase &database, CacheWriteStatistics &writes, const void *record,
                                             std::size_t bytes, const void *key, std::size_t keyBytes,
                                             const char *updateError, const char *insertError)
        {
            ++writes.attempts;
            if (database.dfaQuery(key, keyBytes, 0, 0x37))
            {
                const auto position = database.dfaAbs();
                database.dfaGetAbsLock(nullptr, position, 0, 0);
                if (!database.dfaUpdateDup(record, bytes))
                {
                    database.internal_error(updateError, -1);
                }
            }
            else if (!database.dfaInsertDup(record, bytes))
            {
                database.internal_error(insertError, -1);
            }
            database.dfaRstBlk();
        }

        struct CachePolicy
        {
                RecordTable table;
                std::size_t numberOffset;
                std::size_t numberBytes;
                std::size_t dirtyOffset;
                const char *updateError;
                const char *insertError;
        };

        inline CachePolicy cachePolicy(const ItemRecord *)
        {
            return {RecordTable::item, 0, 4, offsetof(ItemRecord, dirtyAt3E0), "Failupditem", "Failinsitem"};
        }

        inline CachePolicy cachePolicy(const SpellRecord *)
        {
            return {RecordTable::spell, 0, 2, offsetof(SpellRecord, dirtyAt100), "Failupdspell", "Failinsspell"};
        }

        inline CachePolicy cachePolicy(const RaceRecord *)
        {
            return {RecordTable::race, 0, 2, offsetof(RaceRecord, dirtyAt64), "Failupdrace", "Failinsrace"};
        }

        inline CachePolicy cachePolicy(const ClassRecord *)
        {
            return {RecordTable::profession, 0, 2, offsetof(ClassRecord, dirtyAt68), "Failupdclass", "Failinsclass"};
        }

        inline CachePolicy cachePolicy(const ShopRecord *)
        {
            return {RecordTable::shop, 0, 4, offsetof(ShopRecord, dirtyAt1DC), "Failupdshop", "Failinsshop"};
        }

        inline CachePolicy cachePolicy(const MonsterRecord *)
        {
            return {RecordTable::monster, 0, 4, 0x140, "Failupdmonst", "Failinsactmons"};
        }

        inline CachePolicy cachePolicy(const KnownMonsterRecord *)
        {
            return {RecordTable::knownMonster,
                    0,
                    4,
                    offsetof(KnownMonsterRecord, dirtyAt1BC),
                    "Failupdknmonst",
                    "Failinsknmons"};
        }

        inline CachePolicy cachePolicy(const RoomRecord *)
        {
            return {RecordTable::room, 4, 4, 0x5f8, "Failupdroom", "Failinsroom"};
        }

        inline std::uint32_t readRecordNumber(const void *record, std::size_t offset, std::size_t bytes)
        {
            const auto *data = static_cast<const unsigned char *>(record) + offset;
            std::uint32_t value = 0;
            for (std::size_t i = 0; i < bytes; ++i)
            {
                value |= std::uint32_t(data[i]) << (i * 8);
            }
            return value;
        }
    } // namespace detail

    // 00433570/00433613 imported database boundary for MessageCache. The cache
    // owns the dirty gate/clear and occupancy changes; this adapter owns dfa calls.
    class DatabaseMessageTable final : public MessageTable
    {
        public:
            DatabaseMessageTable(RecordDatabase &database, CacheWriteStatistics &writes)
                : database_(database), writes_(writes)
            {
            }

            bool load(std::uint32_t number, MessageRecord &record) override
            {
                database_.dfaSetBlk(RecordTable::message);
                return database_.dfaAcqLock(&record, sizeof record, &number, sizeof number, 0, 5, 0);
            }

            void finishLoad() override
            {
                database_.dfaRstBlk();
            }

            void save(const MessageRecord &record) override
            {
                database_.dfaSetBlk(RecordTable::message);
                detail::writeSelectedCacheRecord(database_, writes_, &record, sizeof record, &record.number,
                                                 sizeof record.number, "Failupdmess", "Failinsmess");
            }

        private:
            RecordDatabase &database_;
            CacheWriteStatistics &writes_;
    };

    // Shared implementation of eight closely related DLL cache families. Exact
    // exported names are exposed below. Slots are owned and never resized. Only
    // the last-used slot is avoided on a miss; older record POINTERS can be evicted.
    // Copy a record when it must survive more than the DLL's immediate cache use.
    template <class Record> class LogicalRecordCache
    {
        public:
            LogicalRecordCache(std::uint32_t maxSlotIndex, RecordDatabase &database, CacheWriteStatistics &writes)
                : policy_(detail::cachePolicy(static_cast<const Record *>(nullptr))),
                  maximum_(checkMaximum(maxSlotIndex)), database_(database), writes_(writes),
                  slots_(static_cast<std::size_t>(maximum_) + 1)
            {
                if (policy_.table == RecordTable::monster)
                {
                    for (auto &record : slots_)
                    {
                        setEmptyMonster(record);
                    }
                }
            }

            CacheStatistics statistics;
            // The original cache-family globals are initialized to -1. This matters
            // on the first miss when the hashed/empty replacement is slot zero.
            std::uint32_t lastUsedSlot = 0xffffffffu;

            Record &slot(std::uint16_t index)
            {
                return slots_.at(index);
            }

            std::uint32_t maximumSlotIndex() const
            {
                return maximum_;
            }

            // mem_get_* originally calls ptrblok with a 16-bit slot and table-specific
            // block handle. The local x86 WGS ptrblok uses the low WORD and computes an
            // unchecked block pointer even beyond configured capacity. This internal
            // owned-storage accessor returns null beyond slots_; the exported
            // mem_get_* wrappers below preserve their original pointer results.
            Record *memory(std::uint16_t index)
            {
                return index < slots_.size() ? &slots_[index] : nullptr;
            }

            void clear(std::uint16_t index)
            {
                auto *record = memory(index);
                if (record)
                {
                    if (policy_.table == RecordTable::monster)
                    {
                        setEmptyMonster(*record);
                    }
                    else
                    {
                        std::memset(record, 0, sizeof *record);
                    }
                    return;
                }
                switch (policy_.table)
                {
                case RecordTable::item:
                    database_.shocst("Error with an item", "Item NULL");
                    break;
                case RecordTable::spell:
                    database_.shocst("Error with spell", "Spell NULL");
                    break;
                case RecordTable::race:
                    database_.shocst("Error with race", "Race NULL");
                    break;
                case RecordTable::profession:
                    database_.shocst("Error with class", "Class NULL");
                    break;
                case RecordTable::shop:
                    database_.shocst("Error with shop", "Shop NULL");
                    break;
                case RecordTable::monster:
                    database_.shocst("Error with a monster", "Monster NULL");
                    break;
                case RecordTable::knownMonster:
                    database_.shocst("Error with a known monster", "Known Monster NULL");
                    break;
                case RecordTable::room:
                    database_.shocst("Error with a room", "Room NULL");
                    break;
                }
            }

            // clear_*_to_null includes the configured maximum index. Neither clear
            // routine adjusts occupancy, hit/miss counts, or last-used slot.
            void clearAll()
            {
                clearAll(static_cast<std::int32_t>(maximum_));
            }

            void clearAll(const std::int32_t &maximum)
            {
                clear_native_cache_slots(maximum, [this](std::uint16_t index) { clear(index); });
            }

            // get_{item,spell,race,class,shop,known_monster,monster,room}_data.
            // number=room number for the room family; map is the second DLL argument.
            Record *get(std::uint32_t number, std::uint32_t map = 0)
            {
                const auto first = number % maximum_;
                std::optional<std::uint32_t> empty;
                std::optional<std::uint32_t> emptyMonster;
                for (auto index = first; index <= maximum_; ++index)
                {
                    auto &record = slots_[index];
                    const auto id = recordNumber(record);
                    if (id == number &&
                        (policy_.table != RecordTable::room || detail::readRecordNumber(&record, 0, 4) == map))
                    {
                        lastUsedSlot = index;
                        ++statistics.hits;
                        return &record;
                    }
                    if (policy_.table == RecordTable::monster && id == 0xffff && !emptyMonster)
                    {
                        emptyMonster = index;
                    }
                    if (id == 0)
                    {
                        empty = index;
                        break;
                    }
                }
                ++statistics.misses;
                // Active monsters remember a sentinel slot but continue searching.
                auto replacement = emptyMonster.value_or(empty.value_or(first));
                if (replacement == lastUsedSlot)
                {
                    if (++replacement > maximum_)
                    {
                        replacement = first;
                    }
                }
                save(static_cast<std::uint16_t>(replacement));
                auto *loaded = load(number, static_cast<std::uint16_t>(replacement), map);
                if (loaded)
                {
                    lastUsedSlot = replacement;
                }
                return loaded;
            }

            // save_*_from_buffer. The dirty flag is cleared before database failure is
            // known. Return true means a write was attempted, even if its error handler
            // returned after reporting failure. Do not silently restore the dirty flag.
            bool save(std::uint16_t index)
            {
                auto &record = slot(index);
                auto &dirty = reinterpret_cast<unsigned char *>(&record)[policy_.dirtyOffset];
                const auto id = recordNumber(record);
                const bool monsterFamily =
                    policy_.table == RecordTable::monster || policy_.table == RecordTable::knownMonster;
                if (id == 0 || (monsterFamily && id == 0xffff) || dirty == 0)
                {
                    return false;
                }
                std::array<std::uint32_t, 2> roomKey{};
                if (policy_.table == RecordTable::room)
                {
                    database_.dfaSetBlk(policy_.table);
                    roomKey = {detail::readRecordNumber(&record, 0, 4), recordNumber(record)};
                    dirty = 0;
                }
                else
                {
                    dirty = 0;
                    database_.dfaSetBlk(policy_.table);
                }
                const void *key = policy_.table == RecordTable::room ? static_cast<const void *>(roomKey.data())
                                                                     : static_cast<const void *>(&record);
                detail::writeSelectedCacheRecord(database_, writes_, &record, sizeof record, key, keyBytes(),
                                                 policy_.updateError, policy_.insertError);
                return true;
            }

            // load_*_into_buffer. Read straight into the slot, including on failure.
            Record *load(std::uint32_t number, std::uint16_t index, std::uint32_t map = 0)
            {
                auto &record = slot(index);
                if (countsAsOccupied(record))
                {
                    --statistics.occupied;
                }
                // The original passes a 32-bit argument address even for 16-bit keys;
                // the table consumes the key width specified by its record definition.
                const std::array<std::uint32_t, 2> key = policy_.table == RecordTable::room
                                                             ? std::array<std::uint32_t, 2>{map, number}
                                                             : std::array<std::uint32_t, 2>{number, 0};
                database_.dfaSetBlk(policy_.table);
                if (policy_.table == RecordTable::room && !database_.dfaQuery(key.data(), keyBytes(), 0, 0x37))
                {
                    // 00432025 returns directly: NO dfaRstBlk, NO occupancy repair.
                    return nullptr;
                }
                const bool found = database_.dfaAcqLock(&record, sizeof record, key.data(), keyBytes(), 0, 5, 0);
                if (policy_.table == RecordTable::monster)
                {
                    database_.dfaRstBlk();
                }
                if (found)
                {
                    ++statistics.occupied;
                }
                else if (countsAsOccupied(record))
                {
                    ++statistics.occupied;
                }
                else if (policy_.table == RecordTable::monster)
                {
                    setEmptyMonster(record);
                }
                if (policy_.table != RecordTable::monster)
                {
                    database_.dfaRstBlk();
                }
                return found ? &record : nullptr;
            }

        private:
            static std::uint32_t checkMaximum(std::uint32_t maximum)
            {
                if (maximum == 0 || maximum > 32767)
                {
                    throw std::invalid_argument("cache maximum must be 1..32767");
                }
                return maximum;
            }

            std::uint32_t recordNumber(const Record &record) const
            {
                return detail::readRecordNumber(&record, policy_.numberOffset, policy_.numberBytes);
            }

            std::size_t keyBytes() const
            {
                return policy_.table == RecordTable::room ? 8 : policy_.numberBytes;
            }

            bool countsAsOccupied(const Record &record) const
            {
                const auto number = recordNumber(record);
                return number != 0 && (policy_.table != RecordTable::monster || number != 0xffff);
            }

            static void setEmptyMonster(Record &record)
            {
                std::memset(&record, 0, sizeof record);
                const std::uint32_t sentinel = 0xffffu;
                std::memcpy(&record, &sentinel, sizeof sentinel);
            }

            detail::CachePolicy policy_;
            std::uint32_t maximum_;
            RecordDatabase &database_;
            CacheWriteStatistics &writes_;
            std::vector<Record> slots_;
    };

    // Explicit sizes: these are configured maximum slot INDICES, not counts.
    struct CacheSizes
    {
            std::uint32_t items, spells, races, classes, shops, monsters, knownMonsters, rooms;
    };

    class GameRecordCaches : public ItemRecords,
                             public SpellRecords,
                             public RaceRecords,
                             public ClassRecords,
                             public MonsterRecords,
                             public RoomRecords,
                             public ShopRecords
    {
        public:
            GameRecordCaches(CacheSizes sizes, RecordDatabase &database)
                : items(sizes.items, database, writes), spells(sizes.spells, database, writes),
                  races(sizes.races, database, writes), classes(sizes.classes, database, writes),
                  shops(sizes.shops, database, writes), monsters(sizes.monsters, database, writes),
                  knownMonsters(sizes.knownMonsters, database, writes), rooms(sizes.rooms, database, writes)
            {
            }

            CacheWriteStatistics writes;
            LogicalRecordCache<ItemRecord> items;
            LogicalRecordCache<SpellRecord> spells;
            LogicalRecordCache<RaceRecord> races;
            LogicalRecordCache<ClassRecord> classes;
            LogicalRecordCache<ShopRecord> shops;
            LogicalRecordCache<MonsterRecord> monsters;
            LogicalRecordCache<KnownMonsterRecord> knownMonsters;
            LogicalRecordCache<RoomRecord> rooms;

            // 0043216E and 00431ECD use the same unchecked WGS ptrblok address
            // calculation as 004328EE. These wrappers return a pointer only; the
            // guarded internal memory() accessors remain unchanged.
            ItemRecord *mem_get_item(std::uint16_t slot)
            {
                const auto base = reinterpret_cast<std::uintptr_t>(items.memory(0));
                return reinterpret_cast<ItemRecord *>(base + std::uintptr_t(slot) * sizeof(ItemRecord));
            }

            // 004328EE / local WGS ptrblok computes this address without a capacity
            // check. Return the address only; callers must not dereference an invalid
            // slot. The cache's internal memory() accessor keeps its safe guard.
            SpellRecord *mem_get_spell(std::uint16_t slot)
            {
                const auto base = reinterpret_cast<std::uintptr_t>(spells.memory(0));
                return reinterpret_cast<SpellRecord *>(base + std::uintptr_t(slot) * sizeof(SpellRecord));
            }

            // 00432C78 / 00432AB6 also forward the low-WORD slot to WGS ptrblok.
            // Preserve its unchecked address calculation at these exported boundaries;
            // internal memory() access remains guarded.
            RaceRecord *mem_get_race(std::uint16_t slot)
            {
                const auto base = reinterpret_cast<std::uintptr_t>(races.memory(0));
                return reinterpret_cast<RaceRecord *>(base + std::uintptr_t(slot) * sizeof(RaceRecord));
            }

            ClassRecord *mem_get_class(std::uint16_t slot)
            {
                const auto base = reinterpret_cast<std::uintptr_t>(classes.memory(0));
                return reinterpret_cast<ClassRecord *>(base + std::uintptr_t(slot) * sizeof(ClassRecord));
            }

            // 00432E3A has the same unchecked local-WGS ptrblok contract. Keep the
            // owned-storage accessor guarded and reproduce only the exported return.
            ShopRecord *mem_get_shop(std::uint16_t slot)
            {
                const auto base = reinterpret_cast<std::uintptr_t>(shops.memory(0));
                return reinterpret_cast<ShopRecord *>(base + std::uintptr_t(slot) * sizeof(ShopRecord));
            }

            // 00432336 / 00432725 forward low-WORD slots to the same local WGS
            // ptrblok routine. It returns an unchecked relative address; no invalid
            // pointer is dereferenced here. Internal memory() remains guarded.
            MonsterRecord *mem_get_monster(std::uint16_t slot)
            {
                const auto base = reinterpret_cast<std::uintptr_t>(monsters.memory(0));
                return reinterpret_cast<MonsterRecord *>(base + std::uintptr_t(slot) * sizeof(MonsterRecord));
            }

            KnownMonsterRecord *mem_get_known_monster(std::uint16_t slot)
            {
                const auto base = reinterpret_cast<std::uintptr_t>(knownMonsters.memory(0));
                return reinterpret_cast<KnownMonsterRecord *>(base + std::uintptr_t(slot) * sizeof(KnownMonsterRecord));
            }

            RoomRecord *mem_get_room(std::uint16_t slot)
            {
                const auto base = reinterpret_cast<std::uintptr_t>(rooms.memory(0));
                return reinterpret_cast<RoomRecord *>(base + std::uintptr_t(slot) * sizeof(RoomRecord));
            }

            void clear_item(std::uint16_t slot)
            {
                items.clear(slot);
            }

            void clear_spell(std::uint16_t slot)
            {
                spells.clear(slot);
            }

            void clear_race(std::uint16_t slot)
            {
                races.clear(slot);
            }

            void clear_class(std::uint16_t slot)
            {
                classes.clear(slot);
            }

            void clear_shop(std::uint16_t slot)
            {
                shops.clear(slot);
            }

            void clear_monster(std::uint16_t slot)
            {
                monsters.clear(slot);
            }

            void clear_known_monster(std::uint16_t slot)
            {
                knownMonsters.clear(slot);
            }

            void clear_room(std::uint16_t slot)
            {
                rooms.clear(slot);
            }

            void clear_items_to_null()
            {
                items.clearAll();
            }

            void clear_spells_to_null()
            {
                spells.clearAll();
            }

            void clear_races_to_null()
            {
                races.clearAll();
            }

            void clear_classes_to_null()
            {
                classes.clearAll();
            }

            void clear_shops_to_null()
            {
                shops.clearAll();
            }

            void clear_monsters_to_null()
            {
                monsters.clearAll();
            }

            void clear_known_monsters_to_null()
            {
                knownMonsters.clearAll();
            }

            void clear_rooms_to_null()
            {
                rooms.clearAll();
            }

            void clear_items_to_null(const std::int32_t &maximum)
            {
                items.clearAll(maximum);
            }

            void clear_spells_to_null(const std::int32_t &maximum)
            {
                spells.clearAll(maximum);
            }

            void clear_races_to_null(const std::int32_t &maximum)
            {
                races.clearAll(maximum);
            }

            void clear_classes_to_null(const std::int32_t &maximum)
            {
                classes.clearAll(maximum);
            }

            void clear_shops_to_null(const std::int32_t &maximum)
            {
                shops.clearAll(maximum);
            }

            void clear_monsters_to_null(const std::int32_t &maximum)
            {
                monsters.clearAll(maximum);
            }

            void clear_known_monsters_to_null(const std::int32_t &maximum)
            {
                knownMonsters.clearAll(maximum);
            }

            void clear_rooms_to_null(const std::int32_t &maximum)
            {
                rooms.clearAll(maximum);
            }

            const ItemRecord *get_item_data(std::uint32_t id) override
            {
                return items.get(id);
            }

            const SpellRecord *get_spell_data(std::uint32_t id) override
            {
                return spells.get(id);
            }

            const RaceRecord *get_race_data(std::uint32_t id) override
            {
                return races.get(id);
            }

            const ClassRecord *get_class_data(std::uint32_t id) override
            {
                return classes.get(id);
            }

            const MonsterRecord *get_monster_data(std::uint32_t id) override
            {
                return monsters.get(id);
            }

            const KnownMonsterRecord *get_known_monster_data(std::uint32_t id) override
            {
                return knownMonsters.get(id);
            }

            RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
            {
                return rooms.get(room, map);
            }

            ShopRecord *get_shop_data(std::uint32_t id) override
            {
                return shops.get(id);
            }

            bool save_item_from_buffer(std::uint16_t slot)
            {
                return items.save(slot);
            }

            bool save_spell_from_buffer(std::uint16_t slot)
            {
                return spells.save(slot);
            }

            bool save_race_from_buffer(std::uint16_t slot)
            {
                return races.save(slot);
            }

            bool save_class_from_buffer(std::uint16_t slot)
            {
                return classes.save(slot);
            }

            bool save_shop_from_buffer(std::uint16_t slot)
            {
                return shops.save(slot);
            }

            bool save_monster_from_buffer(std::uint16_t slot)
            {
                return monsters.save(slot);
            }

            bool save_known_monster_from_buffer(std::uint16_t slot)
            {
                return knownMonsters.save(slot);
            }

            bool save_room_from_buffer(std::uint16_t slot)
            {
                return rooms.save(slot);
            }

            ItemRecord *load_item_into_buffer(std::uint32_t id, std::uint16_t slot)
            {
                return items.load(id, slot);
            }

            SpellRecord *load_spell_into_buffer(std::uint32_t id, std::uint16_t slot)
            {
                return spells.load(id, slot);
            }

            RaceRecord *load_race_into_buffer(std::uint32_t id, std::uint16_t slot)
            {
                return races.load(id, slot);
            }

            ClassRecord *load_class_into_buffer(std::uint32_t id, std::uint16_t slot)
            {
                return classes.load(id, slot);
            }

            ShopRecord *load_shop_into_buffer(std::uint32_t id, std::uint16_t slot)
            {
                return shops.load(id, slot);
            }

            MonsterRecord *load_monster_into_buffer(std::uint32_t id, std::uint16_t slot)
            {
                return monsters.load(id, slot);
            }

            KnownMonsterRecord *load_known_monster_into_buffer(std::uint32_t id, std::uint16_t slot)
            {
                return knownMonsters.load(id, slot);
            }

            // Unlike get_room_data, this original method takes map BEFORE room.
            RoomRecord *load_room_into_buffer(std::uint32_t map, std::uint32_t room, std::uint16_t slot)
            {
                return rooms.load(room, slot, map);
            }
    };

} // namespace wccmmud
