#pragma once

#include "action_helpers.hpp"

#include <cstdint>

namespace wccmmud
{

struct MatchedActionSettings
{
        // WCCMMUD.INI KID_GLOVES. A failed price/takeitem action restores the
        // successfully removed item numbers when this value is nonzero.
        bool kidGloves = false;
        // DLL 004906c9. test_tournament succeeds only for value 2.
        std::uint8_t gameMode = 0;
        CurrencyRates currencyRates{};
};

struct MatchedActionServices
{
        TextBlockTable &textBlocks;
        MessageCache &messages;
        EquipmentUseState &equipmentUse;
        const CurrencyNames &currencyNames;
};

// Host boundary for operations whose reconstructed implementations require
// substantial subsystem state. The argument values documented on each method
// are the exact constants used by perform_matched_action in the DLL.
class MatchedActionRuntime : public ActionPrimitives,
                             public ActionTeleportRuntime,
                             public ActionMessageOutput,
                             public PlayerRecords,
                             public RoomRecords,
                             public MonsterRecords,
                             public ItemRecords,
                             public SpellRecords,
                             public RaceRecords,
                             public ClassRecords,
                             public InputMatcher,
                             public ActionExecutor
{
    public:
        virtual SpellRecord *allocateSpellData(std::uint32_t spell) = 0;
        virtual void releaseSpellData(SpellRecord *&spell) = 0;
        virtual bool castNoTargetFromAction(SpellRecord *spell, int user, bool actionCast) = 0;

        // addInventoryItem receives uses 0 for KID_GLOVES rollback and -2 for a
        // giveitem action. removeInventoryItem returns the removed uses value even
        // though this interpreter deliberately discards it.
        virtual bool addInventoryItem(int user, std::uint32_t item, std::int32_t uses) = 0;
        virtual bool removeInventoryItem(int user, std::uint32_t item, std::int32_t &uses) = 0;
        virtual int addRoomItem(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden,
                                std::int32_t uses) = 0;
        virtual bool removeRoomItemSlots(std::uint32_t room, std::uint32_t map, std::uint32_t item) = 0;

        // summon uses group 0, generation range 0..32767, source user -1,
        // source flag 1, and bypass-limits true in the native call.
        virtual std::uint32_t summonActionMonster(std::uint32_t room, std::uint32_t map,
                                                  std::uint32_t monsterTemplate) = 0;
        virtual void addQuestExperience(int user, std::uint32_t amount, bool display) = 0;
        virtual std::uint32_t displayLongText(std::uint32_t block, const char *substitution) = 0;
        virtual std::uint32_t displayLongTextToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t block,
                                                    const char *substitution) = 0;
        virtual void performRemoteExitAction(RoomRecord *room, std::uint32_t message, std::int32_t action,
                                             std::int32_t exit) = 0;
};

// 00470209. commands must be writable: the DLL temporarily replaces each ':'
// with NUL and restores it before advancing or returning.
std::uint8_t perform_matched_action(int user, char *commands, const MatchedActionSettings &settings,
                                    MatchedActionServices services, MatchedActionRuntime &runtime);

} // namespace wccmmud
