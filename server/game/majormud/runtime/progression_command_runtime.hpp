#pragma once

#include "world_runtime.hpp"

namespace wccmmud::runtime
{
    struct PlayerCommandHost;

    // Stable host slots and complete native DAT records back both the TRAIN
    // command and the type-eight shop's BUY TRAINING callback.
    std::uint32_t handleProgressionCommand(WorldRuntime &world, PlayerRecord &player, int code, const std::string &line,
                                           RandomSource &random, PlayerCommandHost &host);
    bool trainProgressionLevel(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host);
} // namespace wccmmud::runtime
