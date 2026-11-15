#pragma once

#include "equipment_methods.hpp"
#include "related_methods.hpp"

namespace wccmmud
{

    // The command owns parsing and dispatch. WGServer supplies the current user,
    // argument vector and terminal output; the game supplies record and combat
    // operations through the adapters below.
    class CastCommandRuntime : public BufferedGameOutput
    {
        public:
            virtual int argumentCount() const = 0;
            virtual char *argument(int index) = 0;
            virtual void rstrin() = 0;
            virtual void parsin() = 0;
            virtual bool diagnosticMode(int user) const = 0;
            virtual bool userHasAbility(std::uint32_t ability, const PlayerRecord &player) = 0;
            virtual SpellRecord *allocGetSpellData(std::uint32_t spellId) = 0;
            virtual void freeSpellData(SpellRecord *&spell) = 0;
            virtual bool isInsideAutocombat(int user) = 0;
            virtual void displayAutocombatBroken(int user, bool announce) = 0;
            virtual void killAutocombat(int user, bool clampEnergy) = 0;
            virtual bool restartAutocombat(int user, bool casting) = 0;
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, char *query,
                                                   std::uint32_t &targetType, std::uint32_t &auxiliary, int &ordinal,
                                                   std::uint32_t flags) = 0;
            virtual void castNoTarget(SpellRecord *spell, int user, bool flag) = 0;
            virtual void castUserTarget(SpellRecord *spell, int user, int target, bool flag1, bool flag2) = 0;
            virtual void castMonsterTarget(SpellRecord *spell, int user, std::uint32_t target, bool flag) = 0;
            virtual void castItemTarget(SpellRecord *spell, int user, std::uint32_t target, bool flag) = 0;
    };

    struct CastCommandServices
    {
            PlayerRecords &players;
            ClassRecords &classes;
            SpellRecords &spells;
            SpellbookSearchPrimitives &text;
            MultipleOptions &options;
            EquipmentUseState &equipment;
            CastCommandRuntime &runtime;
    };

    // Children of cmd_cast, separable so a check can record them; the overload without them calls the reconstructed
    // helpers over the services.
    class CastCommandChildren
    {
        public:
            virtual ~CastCommandChildren() = default;
            virtual const SpellRecord *findSpellInSpellbook(int user, char *query, int *wordCount, bool allowFullName,
                                                            int *matchCount) = 0;                   // 0046abb4
            virtual bool userCanUseSpell(const PlayerRecord *player, const SpellRecord *spell) = 0; // 0042029b
            // 0044be21. The DLL asks before a player-target cast and ignores the answer (it sets a flag that is
            // already set), so the default answers false.
            virtual bool isCombattingUser(int user, int target) = 0;
    };

    // 00461273. command 0x1f is CAST; 0x6c is INVOKE. argumentOffset is
    // normally one, but the native dispatcher also invokes this with zero.
    std::uint32_t cmd_cast(PlayerRecord *player, std::uint32_t command, int argumentOffset,
                           CastCommandServices &services);
    std::uint32_t cmd_cast(PlayerRecord *player, std::uint32_t command, int argumentOffset,
                           CastCommandServices &services, CastCommandChildren &children);

} // namespace wccmmud
