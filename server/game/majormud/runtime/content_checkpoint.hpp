#pragma once
#include "autoincrement_table.hpp"
#include "state_archive.hpp"
#include <set>

namespace wccmmud::runtime
{
    inline bool content_database_status(int status, bool writing = false)
    {
        if (status == 0)
        {
            return true;
        }
        if ((!writing && (status == 4 || status == 9 || status == 43)) || (writing && status == 5))
        {
            return false;
        }
        // TODO: returning WG database-error callbacks remain a separate boundary.
        throw std::runtime_error("Content database status " + std::to_string(status));
    }

    template <class Record> void write_content_rows(StateWriter &output, const AutoincrementTable &table)
    {
        output.count(table.rows().size());
        const Record empty{};
        for (const auto &row : table.rows())
        {
            if (row.empty())
            {
                output.value(empty);
            }
            else
            {
                output.raw(row.data(), row.size());
            }
        }
    }

    template <class Record> void read_content_rows(StateReader &input, AutoincrementTable &table, bool full)
    {
        const auto count = input.count(1000000);
        AutoincrementTable::Rows rows;
        std::set<std::uint32_t> restored;
        for (std::uint32_t i = 0; i < count; ++i)
        {
            const auto record = input.value<Record>();
            if (full)
            {
                const auto *begin = reinterpret_cast<const unsigned char *>(&record);
                if (!record.number)
                {
                    const Record empty{};
                    if (std::memcmp(&record, &empty, sizeof record))
                    {
                        throw std::runtime_error("Malformed content tombstone");
                    }
                    rows.emplace_back();
                }
                else
                {
                    rows.emplace_back(begin, begin + sizeof record);
                }
            }
            else
            {
                const auto key = record.number;
                if (!restored.insert(key).second || table.acquire(nullptr, 0, &key, sizeof key, 5) != 0 ||
                    table.update(&record, sizeof record) != 0)
                {
                    throw std::runtime_error("Legacy checkpoint content missing or duplicated");
                }
            }
        }
        if (full)
        {
            table.restore(std::move(rows));
        }
    }
} // namespace wccmmud::runtime
