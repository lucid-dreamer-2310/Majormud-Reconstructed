#pragma once

#include <cstdint>

namespace wccmmud
{

    // cast_no_target and cast_user_target read and write the same DLL globals.
    // One backing object must survive nested calls between those entry points.
    struct SpellDestinationState
    {
            std::uint32_t destinationRoom = 0; // 0048595c
            std::uint32_t destinationMap = 0;  // 00485960
    };

} // namespace wccmmud
