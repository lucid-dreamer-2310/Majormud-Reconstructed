#pragma once

#include <cstddef>

namespace wccmmud
{

    class RandomSource;

    class DirectionAliasRuntime
    {
        public:
            virtual ~DirectionAliasRuntime() = default;
            // Tables 0047FEBC/0047FEE4/0047FF0C receive the byte at +1/+2/+3.
            virtual void setAliasCharacter(std::size_t table, std::size_t direction, std::size_t byte, char value) = 0;
    };

    constexpr std::size_t kDirectionCount = 10;

    // The DLL's three pointer tables reference mutable, process-wide C strings.
    // Returned pointers remain stable and observe later slow-tick writes.
    const char *direction_name(std::size_t direction, std::size_t table = 0);
    DirectionAliasRuntime &shared_direction_aliases();
    void reset_direction_aliases(); // Fresh module initialization / isolated fixtures.

    // Original background_slow loop at 00421629. Kept in one implementation so
    // the native scheduler and the standalone host consume the same 30 RNG calls.
    void randomize_direction_aliases(RandomSource &random, DirectionAliasRuntime &aliases);

} // namespace wccmmud
