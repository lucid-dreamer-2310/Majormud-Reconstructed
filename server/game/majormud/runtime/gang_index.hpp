#pragma once
#include "game_records.hpp"
#include <algorithm>
#include <cstring>
#include <limits>
#include <set>
#include <stdexcept>
#include <vector>

namespace wccmmud::runtime
{
    // Target wccgang2: key 0 = unique, nonmodifiable ZSTRING[20] at +0;
    // key 1 = modifiable, descending UNSIGNED BINARY[4] at +0x28, linked duplicates.
    // Physical slots never move. A sequence records entry into an XP duplicate
    // chain. Appending after an XP change follows the documented linked-chain
    // model. TODO: verify update/rejoin ordering against the target 6.15 engine;
    // later vendor documentation does not prove that engine's exact behavior.
    struct GangIndex
    {
            using Bytes = std::vector<unsigned char>;
            using Rows = std::vector<Bytes>;
            std::vector<std::uint64_t> sequence;
            std::uint64_t nextSequence = 1;
            static_assert(sizeof(GangRecord) == 256 && offsetof(GangRecord, experience) == 0x28);

            static void requireKey(int number)
            {
                if (number != 0 && number != 1)
                {
                    throw std::runtime_error("Gang database: invalid key number");
                }
            }

            static Bytes key(const Bytes &row, int number)
            {
                requireKey(number);
                if (row.size() != sizeof(GangRecord))
                {
                    throw std::runtime_error("Gang record size mismatch");
                }
                const auto offset = number == 0 ? 0 : 0x28;
                return Bytes(row.begin() + offset, row.begin() + offset + (number == 0 ? 20 : 4));
            }

            static int compare(const Bytes &a, const Bytes &b, int number)
            {
                requireKey(number);
                const auto length = number == 0 ? 20u : 4u;
                if (a.size() != length || b.size() != length)
                {
                    throw std::runtime_error("Gang key size mismatch");
                }
                if (number == 1)
                {
                    std::uint32_t x, y;
                    std::memcpy(&x, a.data(), 4);
                    std::memcpy(&y, b.data(), 4);
                    return x > y ? -1 : x < y ? 1 : 0; // Comparisons follow descending key order.
                }
                for (unsigned i = 0; i < 20; ++i)
                {
                    if (a[i] != b[i])
                    {
                        return a[i] < b[i] ? -1 : 1;
                    }
                    if (a[i] == 0)
                    {
                        return 0;
                    }
                }
                return 0;
            }

            std::uint64_t allocate()
            {
                if (nextSequence == std::numeric_limits<std::uint64_t>::max())
                {
                    throw std::runtime_error("Gang index sequence exhausted");
                }
                return nextSequence++;
            }

            void inserted(std::size_t position)
            {
                if (position != sequence.size())
                {
                    throw std::logic_error("Gang index slot mismatch");
                }
                sequence.push_back(allocate());
            }

            void updated(std::size_t position, const Bytes &before, const Bytes &after)
            {
                if (compare(key(before, 1), key(after, 1), 1) != 0)
                {
                    sequence.at(position) = allocate();
                }
            }

            std::vector<std::size_t> ordered(const Rows &rows, int number) const
            {
                requireKey(number);
                if (sequence.size() != rows.size())
                {
                    throw std::logic_error("Gang index size mismatch");
                }
                std::vector<std::size_t> result;
                for (std::size_t i = 0; i < rows.size(); ++i)
                {
                    if (!rows[i].empty())
                    {
                        result.push_back(i);
                    }
                }
                std::sort(result.begin(), result.end(),
                          [&](auto a, auto b)
                          {
                              const auto cmp = compare(key(rows[a], number), key(rows[b], number), number);
                              return cmp != 0 ? cmp < 0 : sequence[a] < sequence[b];
                          });
                return result;
            }

            void fromLegacy(const Rows &rows)
            {
                sequence.clear();
                nextSequence = 1;
                for (std::size_t i = 0; i < rows.size(); ++i)
                {
                    inserted(i);
                }
                validate(rows);
            }

            void validate(const Rows &rows) const
            {
                if (nextSequence == 0 || sequence.size() != rows.size())
                {
                    throw std::runtime_error("Invalid gang index checkpoint");
                }
                std::set<std::uint64_t> seen;
                for (auto n : sequence)
                {
                    if (n == 0 || n >= nextSequence || !seen.insert(n).second)
                    {
                        throw std::runtime_error("Invalid gang duplicate-chain sequence");
                    }
                }
                const auto names = ordered(rows, 0);
                for (std::size_t i = 1; i < names.size(); ++i)
                {
                    if (compare(key(rows[names[i - 1]], 0), key(rows[names[i]], 0), 0) == 0)
                    {
                        throw std::runtime_error("Duplicate gang name in checkpoint");
                    }
                }
            }
    };
} // namespace wccmmud::runtime
