#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    class UseCommandRuntime : public BufferedGameOutput, public ItemRecords, public RoomRecords
    {
        public:
            virtual std::int32_t argumentCount() const = 0;
            virtual const char *argument(std::int32_t index) const = 0;
            virtual void rstrin() = 0;
            virtual void parsin() = 0;
            virtual ItemRecord *findItemInInventory(int user, const char *query, std::int32_t &uses,
                                                    std::int32_t &matchedWords, std::uint8_t &slot,
                                                    std::int32_t &matchCount, std::uint32_t flags) = 0;
            virtual void terminateMultipleMatches(bool discard) = 0;
            virtual bool userCanUse(const PlayerRecord &player, const ItemRecord &item) = 0;

            // Native cmd_look receives the command context (0x6e for READ).
            virtual std::uint32_t cmdLook(PlayerRecord &player, std::int32_t context) = 0;
            virtual std::uint32_t cmdLight(PlayerRecord &player, std::int32_t context) = 0;
            virtual bool performSpecialCommand(int user, std::uint32_t textBlock) = 0;
            virtual void prfPrompt(int user) = 0;
            virtual std::int32_t parseCommand(std::int32_t &command, const char *text) = 0;
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                   std::uint32_t &targetType, std::uint32_t &auxiliary,
                                                   std::int32_t &ordinal, std::uint32_t flags) = 0;
            virtual bool diagnosticsEnabled(int user) const = 0;

            // prf("Target type: %d, target: %d\r") at 00460fc2 pushes only the type;
            // the second %d reads the caller's EDI saved in cmd_use's frame.
            virtual std::int32_t callerSavedEdi() const
            {
                return 0;
            }

            virtual bool useNoTarget(ItemRecord &item, int user, std::int32_t actionType) = 0;
            virtual bool usePlayerTarget(ItemRecord &item, int user, int targetUser, std::int32_t actionType) = 0;
            virtual bool useMonsterTarget(ItemRecord &item, int user, std::uint32_t targetMonster,
                                          std::int32_t actionType) = 0;
            virtual bool useItemTarget(ItemRecord &item, int user, std::uint32_t targetItem) = 0;
            virtual bool useSpellTarget(ItemRecord &item, int user, std::uint32_t targetSpell) = 0;
            virtual void deductItemCharge(int user, ItemRecord *item, std::int32_t &uses) = 0;
    };

    // 00460d5c. `actionType` is the parser's original second parameter; 0x6e is
    // the READ form and other values select ordinary item-use behavior.
    std::uint32_t cmd_use(PlayerRecord *player, std::int32_t actionType, UseCommandRuntime &runtime);

} // namespace wccmmud
