#pragma once

#include "item_inventory_methods.hpp"

namespace wccmmud
{

    class ActionTargetRuntime : public GameSessions,
                                public RoomRecords,
                                public MonsterRecords,
                                public SpellRecords,
                                public InventorySearchRuntime
    {
        public:
            virtual void reportFindResult(int matches, std::uint32_t type, std::uint32_t result) = 0;
            virtual void reportMissingRoomMonster(std::uint32_t room, std::uint32_t map, std::uint32_t monster,
                                                  bool hiddenPass) = 0;
    };

    // 004699fc. Mutates query temporarily while trying shortened names.
    std::uint32_t find_action_target(std::uint32_t room, std::uint32_t map, char *query, std::uint32_t *targetType,
                                     std::uint32_t *auxiliary, int *matchCount, std::uint32_t flags,
                                     MultipleOptions &options, ActionTargetRuntime &runtime);

} // namespace wccmmud
