#pragma once

#include "player_methods.hpp"

namespace wccmmud
{

    // Recovered name for FUN_00414c39. The DLL calls this after changing the
    // experience total. It never raises a level; that is a separate path.
    void lower_level_to_match_experience(PlayerRecord &player, ClassRecords &classes, RaceRecords &races);

    // Recovered name for FUN_00414d23, called from load_player. It rewrites old
    // ability IDs and applies a one-time legacy quest penalty.
    void normalize_loaded_player_abilities(PlayerRecord *player, ClassRecords &classes, RaceRecords &races,
                                           BufferedGameOutput &output);

} // namespace wccmmud
