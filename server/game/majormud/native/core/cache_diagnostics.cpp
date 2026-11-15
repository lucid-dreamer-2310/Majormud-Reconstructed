#include "cache_diagnostics.hpp"

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        template <class Cache> std::uint32_t countDirty(Cache &cache, std::size_t dirtyOffset)
        {
            std::uint32_t count = 0;
            for (std::uint32_t slot = 0; slot <= cache.maximumSlotIndex(); ++slot)
            {
                const auto *record = cache.memory(static_cast<std::uint16_t>(slot));
                const auto *bytes = reinterpret_cast<const std::uint8_t *>(record);
                if (bytes[dirtyOffset] != 0)
                {
                    ++count;
                }
            }
            return count;
        }

    } // namespace

    std::uint32_t count_dirty_rooms(LogicalRecordCache<RoomRecord> &cache)
    {
        return countDirty(cache, 0x5f8);
    }

    std::uint32_t count_dirty_items(LogicalRecordCache<ItemRecord> &cache)
    {
        return countDirty(cache, offsetof(ItemRecord, dirtyAt3E0));
    }

    std::uint32_t count_dirty_active_monsters(LogicalRecordCache<MonsterRecord> &cache)
    {
        return countDirty(cache, 0x140);
    }

    std::uint32_t count_dirty_known_monsters(LogicalRecordCache<KnownMonsterRecord> &cache)
    {
        return countDirty(cache, offsetof(KnownMonsterRecord, dirtyAt1BC));
    }

    std::uint32_t count_dirty_spells(LogicalRecordCache<SpellRecord> &cache)
    {
        return countDirty(cache, offsetof(SpellRecord, dirtyAt100));
    }

    std::uint32_t count_dirty_classes(LogicalRecordCache<ClassRecord> &cache)
    {
        return countDirty(cache, offsetof(ClassRecord, dirtyAt68));
    }

    std::uint32_t count_dirty_races(LogicalRecordCache<RaceRecord> &cache)
    {
        return countDirty(cache, offsetof(RaceRecord, dirtyAt64));
    }

    std::uint32_t count_dirty_shops(LogicalRecordCache<ShopRecord> &cache)
    {
        return countDirty(cache, offsetof(ShopRecord, dirtyAt1DC));
    }

    std::uint32_t count_dirty_bankbooks(BankbookCache &cache)
    {
        std::uint32_t count = 0;
        for (std::uint32_t slot = 0; slot <= cache.maximumSlotIndex(); ++slot)
        {
            const auto *record = cache.mem_get_bankbook(static_cast<std::uint16_t>(slot));
            if (record->dirty != 0)
            {
                ++count;
            }
        }
        return count;
    }

    std::uint32_t count_dirty_messages(MessageCache &cache)
    {
        std::uint32_t count = 0;
        for (std::uint32_t slot = 0; slot <= cache.maximumSlotIndex(); ++slot)
        {
            const auto *record = cache.mem_get_message(static_cast<std::uint16_t>(slot));
            if (record->trailing[8] != 0)
            {
                ++count;
            }
        }
        return count;
    }

    std::uint32_t count_dirty_gangs(GangCache &cache)
    {
        std::uint32_t count = 0;
        for (std::uint32_t slot = 0; slot <= cache.maximumSlotIndex(); ++slot)
        {
            const auto *record = cache.mem_get_gang(static_cast<std::uint16_t>(slot));
            if (record->dirty != 0)
            {
                ++count;
            }
        }
        return count;
    }

    namespace
    {

        void resetHitsAndMisses(CacheStatistics &statistics)
        {
            statistics.misses = 0;
            statistics.hits = 0;
        }

        std::string signedDwordDecimal(std::uint32_t value)
        {
            static_assert(sizeof(value) == sizeof(std::int32_t));
            std::int32_t signedValue{};
            std::memcpy(&signedValue, &value, sizeof signedValue);
            return std::to_string(signedValue);
        }

        void appendStatisticsRow(std::string_view label, std::uint32_t size, std::uint32_t used, std::uint32_t hits,
                                 std::uint32_t misses, std::uint32_t modified, BufferedGameOutput &output)
        {
            char line[160]{};
            std::snprintf(line, sizeof line, "%-17.*sSize: %-5u Used: %-5u Hits: %-5u Miss: %-5u Mod: %-5u\r",
                          static_cast<int>(label.size()), label.data(), size, used, hits, misses, modified);
            output.append(line);
        }

        template <class Cache, class Counter>
        void appendCacheStatisticsRow(std::string_view label, Cache &cache, Counter counter, BufferedGameOutput &output)
        {
            // The DLL calls the dirty counter first, then samples misses, hits,
            // occupancy, and the configured maximum in that order.
            const auto modified = counter(cache);
            const auto misses = cache.statistics.misses;
            const auto hits = cache.statistics.hits;
            const auto used = cache.statistics.occupied;
            const auto size = cache.maximumSlotIndex() + 1;
            appendStatisticsRow(label, size, used, hits, misses, modified, output);
        }

        void appendMessageStatisticsRow(MessageCache &messages, BufferedGameOutput &output)
        {
            const auto modified = count_dirty_messages(messages);
            const auto misses = messages.misses();
            const auto hits = messages.hits();
            const auto used = messages.occupied();
            const auto size = messages.maximumSlotIndex() + 1;
            appendStatisticsRow("Messages:", size, used, hits, misses, modified, output);
        }

    } // namespace

    // 00430f26. Occupancy and the shared write-attempt count are deliberately not
    // cleared. The timer is sampled after sending the acknowledgement.
    template <class Records>
    void clearStatisticsImpl(BufferStatisticsState &state, Records &records, BankbookCache &bankbooks,
                             MessageCache &messages, GangCache &gangs, BufferStatisticsClock &clock,
                             BufferedGameOutput &output)
    {
        resetHitsAndMisses(records.rooms.statistics);
        resetHitsAndMisses(records.items.statistics);
        resetHitsAndMisses(records.monsters.statistics);
        resetHitsAndMisses(records.knownMonsters.statistics);
        resetHitsAndMisses(records.spells.statistics);
        resetHitsAndMisses(records.classes.statistics);
        resetHitsAndMisses(records.races.statistics);
        resetHitsAndMisses(records.shops.statistics);
        resetHitsAndMisses(bankbooks.statistics);
        messages.clearStatistics();
        resetHitsAndMisses(gangs.statistics);
        output.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
        output.append("Cleared\r");
        output.tell_user(output.currentUser());
        state.startedAt = clock.hrtval();
    }

    // 00431184. hrtval is a wrapping 32-bit host tick. The original prints both
    // the signed 32-bit difference and its logical upper sixteen bits in the heading.
    template <class Records>
    void displayBufferStatisticsImpl(const BufferStatisticsState &state, Records &records, BankbookCache &bankbooks,
                                     MessageCache &messages, GangCache &gangs, BufferStatisticsClock &clock,
                                     BufferedGameOutput &output)
    {
        const auto elapsed = clock.hrtval() - state.startedAt;
        output.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
        output.append("Buffer Statistics: (" + signedDwordDecimal(elapsed) + " - " + std::to_string(elapsed >> 16) +
                      " Sec)\r");
        appendCacheStatisticsRow("Rooms:", records.rooms, count_dirty_rooms, output);
        appendCacheStatisticsRow("Items:", records.items, count_dirty_items, output);
        appendCacheStatisticsRow("Active Monsters:", records.monsters, count_dirty_active_monsters, output);
        appendCacheStatisticsRow("Known Monsters:", records.knownMonsters, count_dirty_known_monsters, output);
        appendCacheStatisticsRow("Spells:", records.spells, count_dirty_spells, output);
        appendCacheStatisticsRow("Classes:", records.classes, count_dirty_classes, output);
        appendCacheStatisticsRow("Races:", records.races, count_dirty_races, output);
        appendCacheStatisticsRow("Shops:", records.shops, count_dirty_shops, output);
        appendCacheStatisticsRow("Bankbooks:", bankbooks, count_dirty_bankbooks, output);
        appendMessageStatisticsRow(messages, output);
        appendCacheStatisticsRow("Gangs:", gangs, count_dirty_gangs, output);
        output.tell_user(output.currentUser());
    }

    void clear_statistics(BufferStatisticsState &state, GameRecordCaches &records, BankbookCache &bankbooks,
                          MessageCache &messages, GangCache &gangs, BufferStatisticsClock &clock,
                          BufferedGameOutput &output)
    {
        clearStatisticsImpl(state, records, bankbooks, messages, gangs, clock, output);
    }

    void display_buffer_statistics(const BufferStatisticsState &state, GameRecordCaches &records,
                                   BankbookCache &bankbooks, MessageCache &messages, GangCache &gangs,
                                   BufferStatisticsClock &clock, BufferedGameOutput &output)
    {
        displayBufferStatisticsImpl(state, records, bankbooks, messages, gangs, clock, output);
    }

    void clear_statistics(BufferStatisticsState &state, BufferStatisticsCaches &records, BankbookCache &bankbooks,
                          MessageCache &messages, GangCache &gangs, BufferStatisticsClock &clock,
                          BufferedGameOutput &output)
    {
        clearStatisticsImpl(state, records, bankbooks, messages, gangs, clock, output);
    }

    void display_buffer_statistics(const BufferStatisticsState &state, BufferStatisticsCaches &records,
                                   BankbookCache &bankbooks, MessageCache &messages, GangCache &gangs,
                                   BufferStatisticsClock &clock, BufferedGameOutput &output)
    {
        displayBufferStatisticsImpl(state, records, bankbooks, messages, gangs, clock, output);
    }

} // namespace wccmmud
