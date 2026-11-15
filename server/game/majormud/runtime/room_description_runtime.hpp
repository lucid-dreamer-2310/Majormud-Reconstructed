#pragma once

#include "dat_store.hpp"

#include <string>

namespace wccmmud::runtime
{

    // Render the native room/shop description fields through their recovered
    // display method. The converted records are copied before native depadding.
    std::string renderLongRoomDescriptionRaw(const DatStore &data, const RoomDefinition &room);

} // namespace wccmmud::runtime
