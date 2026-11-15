#pragma once

#include "character_methods.hpp"

namespace wccmmud
{

    class MonsterMoveRuntime : public RoomRecords,
                               public MonsterRecords,
                               public SpellRecords,
                               public ItemRecords,
                               public RandomSource,
                               public RoomBroadcast
    {
        public:
            // Cache records are mutable in the DLL. Keep that operation explicit here.
            virtual MonsterRecord *mutableMonster(std::uint32_t number) = 0;
    };

    // 004252f3: 2=missing monster, 1=moved, 0=blocked or failed.
    std::uint8_t move_monster(std::uint32_t monsterNumber, int direction, int notifiedUser, bool followerMove,
                              MonsterMoveRuntime &runtime);

} // namespace wccmmud
