#pragma once

#include "character_methods.hpp"
#include "exit_updates.hpp"

#include <cstddef>
#include <cstdint>

namespace wccmmud
{

    void fling_open_exit(RoomRecord &room, std::size_t exit, int excludedUser, RoomRecords &rooms,
                         ExitUpdateQueue &updates, ExitUpdateScheduler &scheduler, RoomBroadcast &output);

    std::int32_t bash_exits_with_spell(int user, RoomRecord *room, std::int32_t chance, RoomRecords &rooms,
                                       ExitUpdateQueue &updates, ExitUpdateScheduler &scheduler, RoomBroadcast &output,
                                       RandomSource &random);

} // namespace wccmmud
