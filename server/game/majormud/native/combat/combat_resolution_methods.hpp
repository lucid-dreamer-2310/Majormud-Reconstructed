#pragma once

#include "character_methods.hpp"
#include "runtime_helpers.hpp"

#include <cstdint>

namespace wccmmud
{

    class MonsterDeathRuntime : public RoomBroadcast, public RoomRecords, public MonsterRecords, public ItemRecords
    {
        public:
            virtual KnownMonsterRecord *getKnownMonsterForUpdate(std::uint32_t number) = 0;
            virtual ItemRecord *getItemForUpdate(std::uint32_t number) = 0;
            virtual void performDeathSpell(std::uint16_t spell, KnownMonsterRecord &known, MonsterRecord &monster) = 0;
            virtual bool removeLogicalFromMonster(ItemRecord &item, std::uint32_t monsterNumber) = 0;
            virtual void disposeItemInRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item,
                                           std::int32_t uses) = 0;
            // Native delete_monster returns zero on success.
            virtual int deleteMonster(std::uint32_t number) = 0;
            virtual void recycleMonsterNumber(std::uint32_t number) = 0;
            virtual std::uint16_t currentPackedDate() = 0;
            virtual std::uint16_t currentPackedTime() = 0;
    };

    bool check_kill_monster(MonsterRecord *monster, int killerUser, std::uint16_t cycleStartMinutes,
                            const CurrencyNames &currencyNames, MessageCache &messages, MonsterDeathRuntime &runtime);

    // Native combat uses shared globals for the temporary fighters, attack result,
    // output buffer and current attack type. The reconstruction makes each one an
    // explicit argument while leaving record mutation behind this narrow adapter.
    class MonsterCombatResolutionRuntime : public RoomBroadcast,
                                           public MonsterRecords,
                                           public SpellRecords,
                                           public ItemRecords,
                                           public RandomSource
    {
        public:
            virtual MonsterRecord *getMonsterForUpdate(std::uint32_t number) = 0;
            virtual bool checkKillMonster(MonsterRecord &monster, int attackerUser) = 0;
            virtual void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                              std::uint32_t targetMonster, std::uint32_t roomNumber,
                                              std::uint32_t mapNumber) = 0;
            virtual void killAutocombatAgainstMonster(std::uint32_t monsterNumber) = 0;

            // Verified children of attack_monster_monster, reached through defaults
            // so a controlled comparison can record them.
            virtual bool monsterHasAbility(std::uint32_t ability, const MonsterRecord &monster,
                                           const KnownMonsterRecord *known);
            virtual std::int32_t monsterAbilityValue(std::uint32_t ability, const MonsterRecord &monster);
            virtual bool moveMonsterToFighter(const MonsterRecord *monster, FighterView *fighter,
                                              std::int32_t attackIndex, std::int8_t requestedMode,
                                              const AttackCommandState &attackState, std::int32_t ratingPenalty,
                                              MessageCache &messages);
            virtual AttackResult *calculateAttack(FighterView *attacker, const FighterView *defender,
                                                  const AutocombatState &state, AttackResult &result);
    };

    int attack_monster_monster(std::uint32_t attackerNumber, std::uint32_t defenderNumber,
                               AttackCommandState &attackState, AutocombatState &autocombat, std::int32_t ratingPenalty,
                               MessageCache &messages, MonsterCombatResolutionRuntime &runtime);

    struct PlayerCombatResolutionSettings
    {
            std::uint8_t combatRoomPolicy = 0;               // 004906c9
            bool arenaCombatExemption = false;               // 004790e8
            std::int32_t maximumHostileLevelDifference = -1; // 00482d8c
            std::uint8_t dazeRounds = 0;                     // low byte of 00482d24
            const EvilEntry *evilEntries = nullptr;          // 00488180
    };

    // Player combat calls several already reconstructed subsystems whose concrete
    // adapters own more state than this method. These callbacks keep those calls
    // explicit without making the combat routine inherit every command/runtime
    // interface in the project.
    class PlayerCombatResolutionRuntime : public FighterConstructionRuntime, public RoomBroadcast
    {
        public:
            virtual std::uint8_t diagnosticMode(int user) const = 0;
            virtual void prfPrompt(int user) = 0;
            virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
            virtual void stopUsersExit(int user) = 0;
            virtual bool checkConfusion(int user, PlayerRecord &player) = 0;
            virtual std::uint8_t addEvilPoints(int user, int otherUser, std::int32_t points, std::uint8_t timer,
                                               std::uint8_t mode) = 0;
            virtual std::uint32_t checkKillUser(PlayerRecord &player, int user) = 0;
            virtual std::uint8_t usePlayerTarget(const ItemRecord &sourceItem, int user, int targetUser,
                                                 std::int32_t actionType) = 0;
            virtual void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                              std::uint32_t targetMonster, std::uint32_t roomNumber,
                                              std::uint32_t mapNumber) = 0;

            // Player flag +0x700 bit 1 selects WGSERVER's btuclo/btuinj/btuxmt
            // delivery path. The adapter emits the same notice and prompt through that
            // path; ordinary terminals are formatted directly by attack_user_user.
            virtual void sendInjectedAttackNotice(int targetUser, std::string_view attackerName) = 0;

            // Verified children of attack_user_user, reached through defaults so a
            // controlled comparison can record them.
            virtual bool hostileTargetAllowed(const PlayerRecord &attacker, const PlayerRecord &defender,
                                              int attackerUser, int defenderUser,
                                              const PlayerCombatResolutionSettings &settings);
            virtual bool isCombattingUser(int user, int target, const AutocombatState &autocombat);
            virtual void engageAutocombat(int user, int targetUser, int targetMonster, std::uint8_t casting,
                                          std::uint32_t spellId, AutocombatState &autocombat);
            virtual void killAutocombat(int user, bool clampEnergy, AutocombatState &autocombat);
            virtual void knockPlayerDown(PlayerRecord &player);
            virtual std::int32_t itemAbilityValue(std::uint32_t ability, std::uint32_t item);
            virtual bool itemHasAbility(std::uint32_t ability, const ItemRecord &item);
            virtual std::int32_t spellAbilityValue(std::uint32_t ability, std::uint32_t spell);
            virtual bool spellHasAbility(std::uint32_t ability, std::uint32_t spell);
            virtual std::int32_t encumbrancePercent(PlayerRecord &player);
            virtual AttackResult *calculateAttack(FighterView *attacker, const FighterView *defender,
                                                  const AutocombatState &state, AttackResult &result);
    };

    int attack_user_user(int attackerUser, int defenderUser, bool announceEngagement, AttackCommandState &attackState,
                         AutocombatState &autocombat, const PlayerCombatResolutionSettings &settings,
                         PlayerCombatResolutionRuntime &runtime);

    struct UserMonsterCombatResolutionSettings
    {
            std::uint8_t combatRoomPolicy = 0; // 004906c9
            std::uint16_t dazeRounds = 0;      // 00482d24
    };

    class UserMonsterCombatResolutionRuntime : public FighterConstructionRuntime,
                                               public RoomBroadcast,
                                               public MonsterRecords
    {
        public:
            virtual std::uint8_t diagnosticMode(int user) const = 0;
            virtual void prfPrompt(int user) = 0;
            virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
            virtual MonsterRecord *getMonsterForUpdate(std::uint32_t number) = 0;
            virtual void slowUpdateMonster(MonsterRecord &monster) = 0;
            virtual std::int16_t sameText(const char *first, const char *second) = 0;
            virtual std::uint8_t addEvilPoints(int user, int otherUser, std::int32_t points, std::uint8_t timer,
                                               std::uint8_t mode) = 0;
            virtual bool checkConfusion(int user, PlayerRecord &player) = 0;
            virtual bool checkKillMonster(MonsterRecord &monster, int killerUser) = 0;
            virtual std::uint32_t checkKillUser(PlayerRecord &player, int user) = 0;
            virtual std::uint8_t useMonsterTarget(const ItemRecord &sourceItem, int user, std::uint32_t targetMonster,
                                                  std::int32_t actionType) = 0;
            virtual void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                              std::uint32_t targetMonster, std::uint32_t roomNumber,
                                              std::uint32_t mapNumber) = 0;
            virtual void killAutocombatAgainstMonster(std::uint32_t monsterNumber) = 0;

            // Verified children of attack_user_monster, reached through defaults so
            // a controlled comparison can record them.
            virtual bool monsterAcceptsWeaponAttack(const PlayerRecord &attacker, const MonsterRecord *monster,
                                                    const KnownMonsterRecord *known);
            virtual bool moveMonsterToFighter(const MonsterRecord *monster, FighterView *fighter,
                                              std::int32_t attackIndex, std::int8_t requestedMode,
                                              const AttackCommandState &attackState, std::int32_t ratingPenalty,
                                              MessageCache &messages);
            virtual void engageAutocombat(int user, int targetUser, int targetMonster, std::uint8_t casting,
                                          std::uint32_t spellId, AutocombatState &autocombat);
            virtual std::int32_t itemAbilityValue(std::uint32_t ability, std::uint32_t item);
            virtual bool itemHasAbility(std::uint32_t ability, const ItemRecord &item);
            virtual std::int32_t spellAbilityValue(std::uint32_t ability, std::uint32_t spell);
            virtual bool spellHasAbility(std::uint32_t ability, std::uint32_t spell);
            virtual void terminateMonsterSpell(MonsterRecord &monster, const SpellRecord &spell, std::int16_t value);
            virtual AttackResult *calculateAttack(FighterView *attacker, const FighterView *defender,
                                                  const AutocombatState &state, AttackResult &result);
    };

    int attack_user_monster(int attackerUser, std::uint32_t monsterNumber, AttackCommandState &attackState,
                            AutocombatState &autocombat, const UserMonsterCombatResolutionSettings &settings,
                            MessageCache &messages, UserMonsterCombatResolutionRuntime &runtime);

    // Monster attacks use the same temporary fighters as player combat, but may
    // spend an attack profile on a spell or robbery attempt. The casting callbacks
    // connect the two pending large casting bodies without hiding their return
    // convention: two means the target path ended combat.
    class MonsterUserCombatResolutionRuntime : public FighterConstructionRuntime,
                                               public RoomBroadcast,
                                               public MonsterRecords,
                                               public TextPrimitives
    {
        public:
            virtual std::uint8_t diagnosticMode(int user) const = 0;
            virtual void prfPrompt(int user) = 0;
            virtual void stopUsersExit(int user) = 0;
            virtual MonsterRecord *getMonsterForUpdate(std::uint32_t number) = 0;
            virtual bool checkMonsterConfusion(MonsterRecord &monster) = 0;
            virtual int castMonsterAttack(MonsterRecord &monster, const KnownMonsterRecord &known, int attackProfile,
                                          int targetUser, PlayerRecord &target, std::uint16_t spellNumber) = 0;
            virtual void selectRandomMonsterSpell(const KnownMonsterRecord &known, MonsterRecord &monster,
                                                  int targetUser, PlayerRecord &target) = 0;
            virtual std::uint32_t checkKillUser(PlayerRecord &player, int user) = 0;
            virtual void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                              std::uint32_t targetMonster, std::uint32_t roomNumber,
                                              std::uint32_t mapNumber) = 0;
    };

    int attack_monster_user(std::uint32_t monsterNumber, int targetUser, AttackCommandState &attackState,
                            AutocombatState &autocombat, MessageCache &messages,
                            MonsterUserCombatResolutionRuntime &runtime);

} // namespace wccmmud
