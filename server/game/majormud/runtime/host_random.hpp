#pragma once

#include <cstdint>

namespace wccmmud::runtime
{

    // WG genrdn/lngrnd from supplied BBSUTILS.C and the official WG 3.2 binary.
    // CW3220MT rand updates its thread-local 32-bit seed and returns bits 16..30.
    // The standalone host owns one stream per GameRuntime. Original host seeding,
    // thread lifetime and interleaving with other modules remain separate work.
    class WorldgroupRandom
    {
        public:
            void seed(std::uint32_t value) noexcept
            {
                state_ = value;
            }

            std::int32_t genrdn(std::int32_t first, std::int32_t second) noexcept
            {
                // The zero-upper-bound check precedes the reversed/equal-bound check.
                if (second == 0)
                {
                    return 0;
                }
                if (first >= second)
                {
                    return first;
                }
                auto value = draw() % second;
                while (value < first)
                {
                    value += draw() % (second - value);
                }
                return value;
            }

        private:
            std::int32_t draw() noexcept
            {
                state_ = state_ * 0x015a4e35u + 1u;
                return static_cast<std::int32_t>((state_ >> 16) & 0x7fffu);
            }

            // TODO: native behavior: this is not a uniform range distribution. For a
            // zero minimum, a large upper bound still cannot yield more than 32767.
            // Preserve the original modulo and extra-draw loop, including its bias.
            std::uint32_t state_ = 1;
    };

} // namespace wccmmud::runtime
