#pragma once

#include <cstdint>
#include <cstring>

namespace wccmmud
{

    // Native clear_*_to_null uses a signed JLE against a shared DWORD maximum,
    // includes slot zero, and passes the low WORD of its INC-wrapped counter.
    // The limit is separate from owned storage capacity and is read each time.
    template <class ClearSlot> void clear_native_cache_slots(const std::int32_t &maximum, ClearSlot clearSlot)
    {
        std::uint32_t bits = 0;
        std::int32_t index = 0;
        while (index <= maximum)
        {
            clearSlot(static_cast<std::uint16_t>(bits));
            ++bits;
            std::memcpy(&index, &bits, sizeof index);
        }
        // TODO: native behavior: INT32_MAX cannot terminate this wrapped loop.
    }

} // namespace wccmmud
