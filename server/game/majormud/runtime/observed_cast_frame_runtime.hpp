#pragma once

#include "room_command_runtime.hpp"

namespace wccmmud::runtime
{

    // Explicit input for an observed caller frame or a declared controlled fixture.
    // Ordinary roots and nested casts retain unknown slots. An observation from one
    // original call is not a default for another call or for the production host.
    std::uint8_t castSharedNoTargetSpellWithFrame(WorldRuntime &world, int user, const SpellRecord *spell,
                                                  std::uint8_t mode, NoTargetCastFrameResidue frame,
                                                  RandomSource &random, PlayerCommandHost &host);

} // namespace wccmmud::runtime
