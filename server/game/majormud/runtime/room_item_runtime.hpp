#pragma once

#include "dat_store.hpp"
#include "game_methods.hpp"

#include <string>

namespace wccmmud::runtime
{
    std::string renderRoomItemsRaw(const DatStore &data, RoomRecord &room, PlayerRecord &player, RandomSource &random,
                                   bool hidden, const CurrencyNames &names);

    // The native visible-item renderer's raw WGSERVER output. Hidden search and
    // mutable room caches are separate runtime paths.
    std::string renderVisibleRoomItemsRaw(const DatStore &data, const RoomDefinition &room, const CurrencyNames &names);

} // namespace wccmmud::runtime
