#pragma once

#include "auxiliary_caches.hpp"
#include "command_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    std::uint32_t count_dirty_rooms(LogicalRecordCache<RoomRecord> &cache);
    std::uint32_t count_dirty_items(LogicalRecordCache<ItemRecord> &cache);
    std::uint32_t count_dirty_active_monsters(LogicalRecordCache<MonsterRecord> &cache);
    std::uint32_t count_dirty_known_monsters(LogicalRecordCache<KnownMonsterRecord> &cache);
    std::uint32_t count_dirty_spells(LogicalRecordCache<SpellRecord> &cache);
    std::uint32_t count_dirty_classes(LogicalRecordCache<ClassRecord> &cache);
    std::uint32_t count_dirty_races(LogicalRecordCache<RaceRecord> &cache);
    std::uint32_t count_dirty_shops(LogicalRecordCache<ShopRecord> &cache);
    std::uint32_t count_dirty_bankbooks(BankbookCache &cache);
    std::uint32_t count_dirty_messages(MessageCache &cache);
    std::uint32_t count_dirty_gangs(GangCache &cache);

    struct BufferStatisticsState
    {
            std::uint32_t startedAt = 0; // DLL 00482018
    };

    // The standalone host owns the same cache families individually. Keep the
    // native statistics logic on their live slots and counters without copying an
    // owning GameRecordCaches aggregate.
    struct BufferStatisticsCaches
    {
            LogicalRecordCache<RoomRecord> &rooms;
            LogicalRecordCache<ItemRecord> &items;
            LogicalRecordCache<MonsterRecord> &monsters;
            LogicalRecordCache<KnownMonsterRecord> &knownMonsters;
            LogicalRecordCache<SpellRecord> &spells;
            LogicalRecordCache<ClassRecord> &classes;
            LogicalRecordCache<RaceRecord> &races;
            LogicalRecordCache<ShopRecord> &shops;
    };

    class BufferStatisticsClock
    {
        public:
            virtual ~BufferStatisticsClock() = default;
            virtual std::uint32_t hrtval() = 0;
    };

    void clear_statistics(BufferStatisticsState &state, GameRecordCaches &records, BankbookCache &bankbooks,
                          MessageCache &messages, GangCache &gangs, BufferStatisticsClock &clock,
                          BufferedGameOutput &output);
    void display_buffer_statistics(const BufferStatisticsState &state, GameRecordCaches &records,
                                   BankbookCache &bankbooks, MessageCache &messages, GangCache &gangs,
                                   BufferStatisticsClock &clock, BufferedGameOutput &output);
    void clear_statistics(BufferStatisticsState &state, BufferStatisticsCaches &records, BankbookCache &bankbooks,
                          MessageCache &messages, GangCache &gangs, BufferStatisticsClock &clock,
                          BufferedGameOutput &output);
    void display_buffer_statistics(const BufferStatisticsState &state, BufferStatisticsCaches &records,
                                   BankbookCache &bankbooks, MessageCache &messages, GangCache &gangs,
                                   BufferStatisticsClock &clock, BufferedGameOutput &output);

} // namespace wccmmud
