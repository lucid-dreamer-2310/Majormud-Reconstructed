#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"
#include "no_target_cast_frame.hpp"

#include "spell_destination_state.hpp"

#include <cstdint>

namespace wccmmud
{

    using NoTargetCastState = SpellDestinationState;

    struct NoTargetCastSettings
    {
            std::uint8_t combatRoomPolicy = 0; // 004906c9
            bool arenaCombatExemption = false; // 004790e8
    };

    // Original entry does not initialize these two frame slots. They can affect
    // ability 17's area-player calculation and ability 8's monster calculation.
    // Observed backing values may be supplied explicitly. Otherwise each slot
    // remains unknown until the native path writes it; an earlier read reports
    // that precise dependency. There are no guessed defaults or entry preflight.
    struct NoTargetCastFrameResidue
    {
            NoTargetCastFrameSlot<std::int32_t, -0x74> damageAtMinus74;
            NoTargetCastFrameSlot<const KnownMonsterRecord *, -0x14> knownMonsterAtMinus14;
    };

    // Named boundaries for the original native helpers and imported host services.
    // All callbacks share record caches, output, settings and autocombat state.
    // A helper may mutate records: callers re-read fields where native code does.
    class NoTargetCastRuntime : public BufferedGameOutput, public RandomSource
    {
        public:
            virtual PlayerRecord *getPlayer(int user) = 0;                                   // 004320d9
            virtual const ClassRecord *getClassData(std::uint32_t number) = 0;               // 00432bd3
            virtual RoomRecord *getRoomData(std::uint32_t room, std::uint32_t map) = 0;      // 0043202c
            virtual MonsterRecord *getMonsterData(std::uint32_t number) = 0;                 // 0043248a
            virtual const KnownMonsterRecord *getKnownMonsterData(std::uint32_t number) = 0; // 0043284d
            virtual const ItemRecord *getItemData(std::uint32_t number) = 0;                 // 00432295
            virtual const SpellRecord *getSpellData(std::uint32_t number) = 0;               // 00432a11
            virtual int terminalCount() const = 0;                                           // host nterms
            virtual bool userInGame(int user) = 0;                                           // 0046b93c
            virtual std::uint8_t diagnosticMode(int user) const = 0;                         // 00479100[user * 0x14]
            virtual const char *abilityName(std::uint16_t number) const = 0;                 // 004869cc
            virtual bool checkConfusion(int user, PlayerRecord *player) = 0;                 // 00420cb2
            virtual void clearSpellToldFlags() = 0;                                          // 0043e3cc
            virtual bool userHasAbility(std::uint32_t ability, int user,
                                        const PlayerRecord *player) = 0; // 0043d570
            virtual std::int32_t getUserAbilityValue(std::uint32_t ability, int user, const PlayerRecord *player,
                                                     std::int32_t fallback, std::int32_t *flags) = 0; // 0043d038
            virtual bool monsterHasAbility(std::uint32_t ability, std::uint32_t number, const MonsterRecord *monster,
                                           const KnownMonsterRecord *known) = 0; // 0043d969
            virtual std::int32_t getMonsterAbilityValue(std::uint32_t ability, std::uint32_t number,
                                                        const MonsterRecord *monster,
                                                        const KnownMonsterRecord *known) = 0; // 0043d71f
            virtual std::int32_t getItemAbilityValue(std::uint32_t ability, std::uint32_t number,
                                                     const ItemRecord *item) = 0; // 0043da8e
            virtual bool itemHasAbility(std::uint32_t ability, std::uint32_t number,
                                        const ItemRecord *item) = 0; // 0043dadd
            virtual bool spellHasAbility(std::uint32_t ability, std::uint32_t number,
                                         const SpellRecord *spell) = 0;          // 0043db62
            virtual bool displayProtectedReason(const PlayerRecord *player) = 0; // 0043cf35
            virtual void displayAutocombatBroken(int user, bool announce) = 0;   // 0044bd6e
            virtual void engageAutocombat(int user, int targetUser, std::uint32_t targetMonster, std::uint8_t mode,
                                          std::uint32_t spell) = 0; // 0044c85f
            virtual int countValidTargets(const SpellRecord *spell, PlayerRecord *caster, int *playerCount,
                                          int *monsterCount, int user, std::uint8_t *flags) = 0; // 0043f3a7
            virtual bool isValidTarget(const SpellRecord *spell, const PlayerRecord *caster, const PlayerRecord *target,
                                       int casterUser, int targetUser,
                                       std::uint8_t *givesEvil) = 0; // 0043ef24
            virtual bool isValidMonsterTarget(const SpellRecord *spell, const PlayerRecord *caster,
                                              std::uint32_t monster, std::uint8_t *ownedByOther,
                                              std::int32_t fifthArgument) = 0; // 0043f1e4
            virtual bool addEvilWarningsToRoom(const SpellRecord *spell, int user,
                                               bool announce) = 0; // 0043fa18
            virtual bool consumeSpellMaterialComponent(PlayerRecord *caster, int user, const SpellRecord *spell,
                                                       std::int32_t item) = 0; // 0043fdcc
            virtual std::int32_t getSpellRandomModifier(const SpellRecord *spell,
                                                        const PlayerRecord *target) = 0; // 0043f608
            // 0043fef4 uses the low 32-bit product before signed division by 100.
            // Bind only to a helper preserving that width (REC-006/MTC-07).
            virtual std::int32_t applyCastingCostModifier(std::int32_t value, const PlayerRecord *caster) = 0;
            virtual void displaySpellSuccess(int casterUser, int targetUser, const SpellRecord *spell,
                                             const PlayerRecord *caster, const char *targetName,
                                             std::int32_t value) = 0; // 0043e433
            virtual int addCastSpellToUser(int targetUser, std::uint32_t spellNumber, std::int32_t rounds,
                                           std::int32_t value, const SpellRecord *spell, int casterUser,
                                           const PlayerRecord *caster, bool replace) = 0;                    // 0043eb53
            virtual void addDurationSpellToRoom(const SpellRecord *spell, std::int32_t value, int user) = 0; // 0043f6dd
            virtual void terminatePlayerSpell(int user, PlayerRecord *player, const SpellRecord *spell,
                                              std::int32_t value,
                                              bool expired) = 0;                             // 00449f4d
            virtual void terminateFirstDurationSixSpell(int user, PlayerRecord *player) = 0; // 0043fca7
            virtual void calculateSecondaryStats(int user, std::uint8_t mode) = 0;           // 0041a424
            virtual void sillySpell(int user, const SpellRecord *spell, int mode) = 0;       // 0043fc13
            virtual bool checkKillUser(PlayerRecord *player, int user) = 0;                  // 00419a33
            virtual bool checkKillMonster(MonsterRecord *monster, int user) = 0;             // 00424eb7
            virtual void knockPlayerDown(int user, PlayerRecord *player) = 0;                // 0043c91d
            virtual void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                              std::uint32_t targetMonster, std::uint32_t room,
                                              std::uint32_t map) = 0;               // 0044c990
            virtual void killAutocombatAgainstMonster(std::uint32_t number) = 0;    // 0044c952
            virtual std::int16_t sameas(const char *first, const char *second) = 0; // 00478bb6
            virtual void copyString(char *destination, const char *source) = 0;     // 004788fe strcpy
            virtual std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t group,
                                                  std::uint32_t monster, std::uint32_t minimum, std::uint32_t maximum,
                                                  int source, std::uint8_t flag, bool bypass) = 0; // 00424361
            virtual void removeArmour(int user, const char *name, bool force) = 0;                 // 0041ce18
            virtual void removeRoomItem(std::uint32_t room, std::uint32_t map,
                                        std::uint32_t itemNumber) = 0; // 0046c241; zero scans all occupied slots
            virtual void performTextBlockAsSpecialCommand(int user, std::int32_t block) = 0;  // 00471d55
            virtual bool spellBashExits(int user, RoomRecord *room, std::int32_t chance) = 0; // 0043fd28
            virtual bool addonEnabled(std::uint32_t map) = 0;                                 // 00416e53
            virtual void stopFollowing(int user, int leader) = 0;                             // 0041de75
            virtual void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map,
                                       std::uint8_t skipEntryEffects) = 0;             // 00416ae6
            virtual void updateRoomUsersStats(const SpellRecord *spell, int user) = 0; // 0043fb9d
            virtual SpellRecord *allocateSpell(std::uint32_t number) = 0;              // 00476f7d
            virtual void freeSpell(SpellRecord *&spell) = 0;                           // 00476f22
            virtual void prfPrompt(int user) = 0;                                      // 004733f4
            virtual void tellRoom(std::uint32_t map, std::uint32_t room, int caster, int target, int kind,
                                  std::uint8_t flag1, std::uint8_t flag2,
                                  std::uint8_t mask) = 0; // 0046b010

            // Explicit memory boundary for native reads through an unchecked/stale
            // template pointer. A missing pointer must fault, never return a guessed 0.
            virtual std::int16_t readKnownMonsterResistance(const KnownMonsterRecord *known) = 0;
            // Supply distinct observed backing values or fresh unknown slots for recursion.
            virtual NoTargetCastFrameResidue nestedCastFrameResidue() = 0;
    };

    // 0043ff1f. Mode is a BYTE: 0 normal, 1 item, 2 upkeep/special (no unhide).
    // Only the low-byte result is defined here; native upper EAX bits can be stale.
    std::uint8_t cast_no_target(const SpellRecord *spell, int casterUser, std::uint8_t mode,
                                NoTargetCastFrameResidue frameResidue, AutocombatState &autocombat,
                                NoTargetCastState &state, const NoTargetCastSettings &settings,
                                NoTargetCastRuntime &runtime);

} // namespace wccmmud
