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

            // Verified children, reached through default virtuals so a check can record them.
            virtual const SpellRecord *findKnownSpell(int user, char *spellName, int *matchedWords, int *matchCount,
                                                      MultipleOptions &options);
            virtual void terminateMultipleMatches(MultipleOptions &options);
            virtual bool addSpellToSpellbook(int user, std::uint32_t spellNumber);
    };

    // `context` is a direction index 0..9 when a key (type 7) is used on an exit, and the caller's action type
    // otherwise. The original indexes the exit arrays with any context, so a key used without a direction reads the
    // room fields that lie past the arrays.
    bool use_no_target(const ItemRecord *sourceItem, int user, std::int32_t context, ExitUpdateQueue &updates,
                       MultipleOptions &options, UseNoTargetRuntime &runtime);

} // namespace wccmmud
