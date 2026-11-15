#pragma once

#include "game_methods.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace wccmmud
{

    struct RoomPopulationCacheEntry
    {
            std::uint32_t roomNumber = 0;
            std::uint32_t mapNumber = 0;
            std::uint8_t userCount = 0;
            std::uint8_t monsterCount = 0;
            std::uint8_t unknown0A[2]{};
    };

    static_assert(sizeof(RoomPopulationCacheEntry) == 0x0c);
    static_assert(offsetof(RoomPopulationCacheEntry, userCount) == 8);

    struct MonsterCreationState
    {
            std::array<RoomPopulationCacheEntry, 0x200> rooms{}; // DLL 004942d0
            std::int32_t nextUser = 0;                           // DLL 0047fba4
            std::int32_t nextCachedRoom = 0;                     // DLL 0047fba8
    };

    class MonsterCreationRuntime : public GameSessions, public PlayerRecords, public RoomRecords, public RandomSource
    {
        public:
            virtual std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t owner,
                                                  std::int32_t monsterNumber, std::int32_t generatorArgument,
                                                  std::int32_t maximumActive, std::int32_t sourceUser,
                                                  std::int32_t argument8, bool fromSpell) = 0;
    };

    // Recovered semantic name for FUN_004232d3.
    void create_monsters(MonsterCreationState &state, MonsterCreationRuntime &runtime);

} // namespace wccmmud
