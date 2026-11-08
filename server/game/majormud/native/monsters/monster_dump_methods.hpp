#pragma once

#include "record_caches.hpp"

#include <cstdint>
#include <filesystem>

namespace wccmmud
{

// 00432630. Dumps the in-memory monster slots and Btrieve monster table.
void dump_active_monsters(std::uint16_t maximumCacheSlot, GameRecordCaches &caches, RecordDatabase &database,
                          const std::filesystem::path &path = "dumpmem.txt");

} // namespace wccmmud
