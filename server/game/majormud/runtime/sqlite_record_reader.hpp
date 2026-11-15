#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace wccmmud::runtime
{

    // Reads the logical Btrieve payloads that the DAT converter stored in data_t.
    // A zero expected length validates the DB without retaining its records.
    bool readSqliteRecords(const std::filesystem::path &path, std::size_t expectedLength,
                           std::vector<std::uint8_t> &records, std::uint64_t &recordCount, std::string &error);

} // namespace wccmmud::runtime
