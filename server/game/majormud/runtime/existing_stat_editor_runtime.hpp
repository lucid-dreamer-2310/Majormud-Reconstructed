#pragma once

#include "player_command_runtime.hpp"

#include <array>

namespace wccmmud::runtime
{

    struct ExistingStatForm
    {
            // DAT order: intellect, willpower, strength, health, agility, charm.
            std::array<std::int16_t, 6> stats{};
            std::string familyName;
            std::uint8_t hairLength = 0;
            std::uint8_t hairColor = 0;
            std::uint8_t eyeColor = 0;
    };

    // Called only after host form validation. The native existing-character path
    // retains the given name and performs its own commit/cancel ordering.
    void finishExistingStatEditor(WorldRuntime &world, PlayerRecord &player, const ExistingStatForm &form, bool save,
                                  RandomSource &random, PlayerCommandHost &host);

} // namespace wccmmud::runtime
