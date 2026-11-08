#pragma once

#include "exit_updates.hpp"
#include "related_methods.hpp"

#include <cstdint>
#include <string>

namespace wccmmud
{

class UseNoTargetRuntime : public BufferedGameOutput,
                           public PlayerRecords,
                           public RoomRecords,
                           public SpellRecords,
                           public SpellbookSearchPrimitives,
                           public ExitUpdateScheduler
{
    public:
        virtual bool userCanUseSpell(const PlayerRecord &player, const SpellRecord &spell) = 0;
        virtual SpellRecord *allocateSpell(std::int32_t spellNumber) = 0;
        virtual void freeSpell(SpellRecord *&spell) = 0;
        virtual bool castNoTarget(SpellRecord &spell, int user, bool fromItem) = 0;
        // Adapter for WGSERVER's single-argument spr() display-name helper.
        virtual std::string displayItemName(const char *itemName) const = 0;
};

// `context` is action type 11 for consumable-style use and a direction
// index 0..9 when the source item is a key (type 7).
bool use_no_target(const ItemRecord *sourceItem, int user, std::int32_t context, ExitUpdateQueue &updates,
                   MultipleOptions &options, UseNoTargetRuntime &runtime);

} // namespace wccmmud
