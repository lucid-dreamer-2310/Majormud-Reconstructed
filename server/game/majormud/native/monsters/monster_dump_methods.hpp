#pragma once

#include "record_caches.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>

namespace wccmmud
{

    // 00432630. Dumps the in-memory monster slots and Btrieve monster table.
    void dump_active_monsters(std::int32_t maximumCacheSlot, GameRecordCaches &caches, RecordDatabase &database,
                              const std::filesystem::path &path = "dumpmem.txt");
    // The same body with the cache-slot lookup (mem_get_monster) supplied by the caller.
    using MonsterSlotLookup = std::function<const MonsterRecord *(std::uint16_t slot)>;
    void dump_active_monsters(std::int32_t maximumCacheSlot, const MonsterSlotLookup &memGetMonster,
                              RecordDatabase &database, const std::filesystem::path &path = "dumpmem.txt");

} // namespace wccmmud
