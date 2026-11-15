#pragma once
#include "player_command_runtime.hpp"

namespace wccmmud::runtime
{
    // WG parsed-input boundary for the reconstructed execute_input dispatcher. The
    // native method owns command, text-exit, spell, emote and speech ordering.
    std::uint32_t handlePlayerInput(WorldRuntime &world, PlayerRecord &player, const std::string &line,
                                    RandomSource &random, bool &fighting, AttackCommandState &attack,
                                    PlayerCommandHost &host, bool pending = false);
} // namespace wccmmud::runtime
