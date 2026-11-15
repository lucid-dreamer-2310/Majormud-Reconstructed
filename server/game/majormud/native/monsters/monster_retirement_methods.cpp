#include "monster_retirement_methods.hpp"

namespace wccmmud
{

    // 004298ec. Room mutations use the logical Btrieve record layout, never a
    // physical offset into the .dat file.
    void retire_monster(MonsterRecord &monster, bool recordKillDate, RetiredMonsterQueue &queue,
                        MonsterRetirementRuntime &runtime)
    {
        const auto monsterNumber = monster.number; // cache entry may be invalid after deletion
        auto *generator = runtime.get_room_data(monster.generatedRoomAt120, monster.mapNumber);
        if (generator)
        {
            if (generator->regenerationCountAt606 != 0)
            {
                generator->dirty = 1;
                --generator->regenerationCountAt606;
            }
            if (generator->areaRecoveryRoomAt5C4 != 0)
            {
                RoomRecord *recovery = generator;
                if (generator->roomNumber != generator->areaRecoveryRoomAt5C4)
                {
                    recovery = runtime.get_room_data(generator->areaRecoveryRoomAt5C4, monster.mapNumber);
                }
                if (recovery && recovery->areaRecoveryStateAt5C0 > 0)
                {
                    recovery->dirty = 1;
                    --recovery->areaRecoveryStateAt5C0;
                }
            }
        }

        auto *current = runtime.get_room_data(monster.roomNumber, monster.mapNumber);
        if (current)
        {
            for (auto &number : current->monsterIds)
            {
                if (number != monsterNumber)
                {
                    continue;
                }
                current->dirty = 1;
                number = 0;
            }
        }

        auto *known = runtime.knownMonsterForUpdate(monster.templateId);
        if (known && known->activeAtA8 != 0)
        {
            known->dirtyAt1BC = 1;
            --known->activeAtA8;
            if (recordKillDate)
            {
                known->dateKilledAtB4 = runtime.today();
                known->timeKilledAtB6 = runtime.now();
            }
        }

        if (monsterNumber != 0xffff && runtime.deleteMonster(monsterNumber) == 0)
        {
            queue.newestFirst.push_front(monsterNumber);
        }
    }

} // namespace wccmmud
