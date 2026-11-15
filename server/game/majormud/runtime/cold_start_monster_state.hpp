#pragma once

#include "game_records.hpp"

#include <algorithm>
#include <iterator>

namespace wccmmud::runtime
{

    // Immutable converted content and legacy MM WORLD 1 checkpoints have no
    // matching local active MonsterRecord table. Clear dynamic references/counts;
    // keep permanent entry templates and every generation definition. This is the
    // user's cold-start reset, not the full native recovery pass: native recovery
    // would also reconstruct counts from active records and generate entry NPCs.
    // MM WORLD 2 restores its own instance records and does not use this reset.
    inline void clearUnrestoredRoomMonsterState(RoomRecord &room)
    {
        std::fill(std::begin(room.monsterIds), std::end(room.monsterIds), 0u);
        room.regenerationCountAt606 = 0;
        room.areaRecoveryStateAt5C0 = 0;
        // buffer_lifecycle.cpp:437-440 clears entry presence when no matching
        // template/map/generated-room instance exists. The template ID is retained.
        room.flagsAt564 &= ~8u;
    }

    inline void clearUnrestoredKnownMonsterState(KnownMonsterRecord &known)
    {
        known.activeAtA8 = 0;
        // +0x1b0/+0x1b2/+0x1b4/+0x1b8 are template values used in generation.
    }

} // namespace wccmmud::runtime
