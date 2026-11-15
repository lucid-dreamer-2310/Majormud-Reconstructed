#pragma once

#include "character_methods.hpp"
#include "item_owner_methods.hpp"
#include "monster_casting_methods.hpp"
#include "monster_methods.hpp"
#include "monster_quickreferences.hpp"
#include "related_methods.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    // DLL globals used by generate_monster. The two recovery bytes remain mutable
    // because a failed room insertion schedules the native cleanup pass.
    struct MonsterGenerationState
    {
            std::uint8_t recoveryInProgress = 0; // 00482134
            std::uint8_t recoveryRequired = 0;   // 00482135
            UniqueMonsterNumberState uniqueNumbers;
            RandomNameState randomName;
    };

    struct MonsterGenerationSettings
    {
            std::uint16_t cycleStartMinutes = 0;        // 0047963a
            std::uint16_t defaultRegenerationDelay = 0; // low word of 00482d0c
            std::uint8_t combatRoomPolicy = 0;          // 004906c9
            bool generationDiagnostics = false;         // 004790d4
    };

    class MonsterGenerationRuntime : public RoomRecords,
                                     public PlayerRecords,
                                     public SpellRecords,
                                     public RoomBroadcast,
                                     public MonsterCastingRuntime,
                                     public ItemOwnerLog,
                                     public UniqueMonsterNumberMemory
    {
        public:
            virtual KnownMonsterRecord *knownMonsterForUpdate(std::uint32_t number) = 0;
            virtual ItemRecord *itemForUpdate(std::uint32_t number) = 0;
            virtual MonsterRecord *activeMonsterForUpdate(std::uint32_t number) = 0;

            virtual std::int32_t lngrnd(std::int32_t first, std::int32_t second) = 0;
            virtual std::uint16_t now() = 0;
            virtual std::uint16_t today() = 0;
            virtual std::uint32_t compactDate(std::uint16_t date) = 0;
            virtual std::uint16_t minutesSinceCycle(std::uint16_t packedTime) = 0;

            virtual bool diagnosticForCurrentUser() const
            {
                return false;
            }

            // The native prf call consumes two substitutions from WCCMSG2. Keeping
            // formatting at the host boundary preserves its format-string behavior.
            virtual void appendMonsterArrivalFormat(std::string_view format, std::string_view first,
                                                    std::string_view second) = 0;
            virtual void logMonsterGeneration(std::string_view text) = 0;

            // Verified children, reached through default virtuals so a check can record them.
            virtual std::uint32_t generationUniqueNumber(UniqueMonsterNumberState &state, RecordDatabase &database);
            virtual const char *generationRandomName(std::uint32_t textBlock, const char *baseName,
                                                     RandomNameState &state, TextBlockTable &blocks);
            virtual bool generationAddLogical(ItemRecord *item, std::uint32_t monster, RecordDatabase &database);
            virtual int generationAddToRoom(RoomRecord *room, std::uint32_t roomNumber, std::uint32_t map,
                                            std::uint32_t monster);
            virtual void generationEntryMovement(std::uint32_t roomNumber, std::uint32_t map);
            virtual void generationCreateSpell(std::uint32_t spell, const KnownMonsterRecord &known,
                                               MonsterRecord &active);
    };

    // 00424361. Native argument order and wildcard values are preserved.
    std::uint32_t generate_monster(std::uint32_t roomNumber, std::uint32_t mapNumber, std::int32_t group,
                                   std::uint32_t explicitMonsterNumber, std::uint32_t minimumGeneration,
                                   std::uint32_t maximumGeneration, int sourceUser, std::uint8_t sourceFlag,
                                   bool bypassLimits, MonsterGenerationState &state,
                                   const MonsterQuickReferenceState &quickReferences,
                                   const MonsterGenerationSettings &settings, RecordDatabase &database,
                                   TextBlockTable &textBlocks, MessageCache &messages,
                                   MonsterGenerationRuntime &runtime);

} // namespace wccmmud
