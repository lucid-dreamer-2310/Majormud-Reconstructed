#pragma once

#include "player_command_runtime.hpp"

namespace wccmmud::runtime
{

    // Command selection and resolution both use recovered native routines.
    std::uint32_t handleCombatCommand(WorldRuntime &world, PlayerRecord &player, int code, const std::string &line,
                                      RandomSource &random, bool &fighting, AttackCommandState &attack,
                                      PlayerCommandHost &host);

    // Full native energy callback, including shared cache scan, flags and reschedule.
    void runWorldEnergyCallback(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                const std::vector<std::uint8_t> &shuffledUsers, const std::int32_t &delay,
                                KickCallback self, KickQueue &kicks, std::string &output);

    void tickNativeCombat(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                          std::vector<std::uint8_t> &shuffledUsers);

} // namespace wccmmud::runtime
