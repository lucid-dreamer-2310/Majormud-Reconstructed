#pragma once

#include "game_methods.hpp"
#include "command_methods.hpp"

namespace wccmmud
{

    // Recovered name for FUN_0043c9c4. Returns false when player is null.
    bool display_player_money(int user, const PlayerRecord *player, PlayerRecords &players, const CurrencyNames &names,
                              BufferedGameOutput &output, CurrencyRates rates = {});

} // namespace wccmmud
