#pragma once

#include "monster_methods.hpp"

#include <deque>

namespace wccmmud
{

    // Native DAT_00480ea8/DAT_00480eac form a doubly linked list whose newest
    // entry is the head. The queue stores the same monster IDs without raw nodes.
    struct RetiredMonsterQueue
    {
            std::deque<std::uint32_t> newestFirst;
    };

    class MonsterRetirementRuntime : public RoomRecords
    {
        public:
            virtual KnownMonsterRecord *knownMonsterForUpdate(std::uint32_t id) = 0;
            // Native delete_monster returns zero when it found and cleared a slot.
            virtual int deleteMonster(std::uint32_t number) = 0;
            virtual std::uint16_t today() = 0;
            virtual std::uint16_t now() = 0;
    };

    // Recovered name for FUN_004298ec, called by monster death and dismissal.
    void retire_monster(MonsterRecord &monster, bool recordKillDate, RetiredMonsterQueue &queue,
                        MonsterRetirementRuntime &runtime);

} // namespace wccmmud
