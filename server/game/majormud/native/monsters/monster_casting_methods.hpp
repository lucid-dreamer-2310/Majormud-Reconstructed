#pragma once

#include "character_methods.hpp"
#include "game_methods.hpp"
#include "spell_effect_methods.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    class MonsterCastingRuntime : public RandomSource
    {
        public:
            virtual void displayMonsterSpellSuccess(int user, const SpellRecord &spell, const MonsterRecord &caster,
                                                    std::string_view targetName, std::int32_t value) = 0;
            virtual void generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t ownerUser,
                                         std::int32_t monsterNumber, std::int32_t argument5, std::int32_t maximumActive,
                                         std::int32_t sourceUser, std::int32_t argument8, bool fromSpell) = 0;
            virtual void monsterCast(MonsterRecord &caster, const KnownMonsterRecord &known, int sourceUser,
                                     int targetUser, const void *target, std::uint16_t spellId) = 0;
            virtual void monsterCastArea(MonsterRecord &caster, const KnownMonsterRecord &known, int sourceUser,
                                         std::uint16_t spellId, std::uint8_t castLevel) = 0;
    };

    // Direct monster-to-player casting has more dependencies than spell
    // selection and self casting. Calls into other reconstructed subsystems stay
    // explicit at this boundary so this routine does not own their global state.
    class MonsterTargetCastRuntime : public RandomSource,
                                     public PlayerRecords,
                                     public SpellRecords,
                                     public RoomRecords,
                                     public ItemRecords,
                                     public UserAbilities,
                                     public RoomBroadcast,
                                     public MonsterSpellSuccessRuntime,
                                     public PlayerSpellTerminationRuntime
    {
        public:
            virtual void prfPrompt(int user) = 0;
            virtual void stopUsersExit(int user) = 0;
            virtual bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *player) = 0;
            virtual std::uint32_t checkKillUser(PlayerRecord &player, int user) = 0;
            virtual void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                              std::uint32_t targetMonster, std::uint32_t roomNumber,
                                              std::uint32_t mapNumber) = 0;
            virtual void calculateSecondaryStats(int user, std::uint8_t mode) = 0;
            virtual std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t ownerUser,
                                                  std::int32_t monsterNumber, std::int32_t argument5,
                                                  std::int32_t maximumActive, std::int32_t sourceUser,
                                                  std::int32_t argument8, bool fromSpell) = 0;
            virtual MonsterRecord *getMonsterForUpdate(std::uint32_t number) = 0;
            virtual void removeArmour(int user, const char *itemName, bool force) = 0;
            virtual void removeItemFromRoom(std::uint32_t room, std::uint32_t map, std::uint32_t itemNumber) = 0;
            virtual void performTextBlockAsSpecialCommand(int user, std::int32_t block) = 0;
            virtual std::int32_t deathHealthThreshold() const = 0;
            virtual bool destinationMapAvailable(std::uint32_t map) = 0;
            virtual void stopFollowing(int leaderUser, int followerUser) = 0;
            virtual void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map, bool skipEntryEffects) = 0;
            virtual int monsterCastArea(MonsterRecord &caster, const KnownMonsterRecord &known, int attackProfile,
                                        std::uint16_t spellId, std::int32_t castLevel) = 0;
    };

    // Exported monster_cast at 00427cc3. A return of two means the target died;
    // one means the attempt was consumed; zero is an invalid or rejected cast.
    int monster_cast(MonsterRecord *caster, const KnownMonsterRecord *known, int attackProfile, int targetUser,
                     PlayerRecord *target, std::uint32_t explicitSpellId, MonsterTargetCastRuntime &runtime);

    class MonsterAreaCastRuntime : public RandomSource,
                                   public PlayerRecords,
                                   public SpellRecords,
                                   public RoomRecords,
                                   public GameSessions,
                                   public UserAbilities,
                                   public MonsterSpellSuccessRuntime,
                                   public PlayerSpellTerminationRuntime
    {
        public:
            // These two callbacks connect already reconstructed helpers whose complete
            // adapter interfaces are wider than this casting body.
            virtual int countValidMonsterTargets(const SpellRecord &spell, const MonsterRecord &caster,
                                                 int &playerCount, int &monsterCount) = 0;
            virtual bool addMonsterDurationSpellToRoom(const SpellRecord &spell, std::int32_t baseValue,
                                                       const MonsterRecord &caster) = 0;
            virtual bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *player) = 0;
            virtual std::uint32_t checkKillUser(PlayerRecord &player, int user) = 0;
            virtual void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                              std::uint32_t targetMonster, std::uint32_t roomNumber,
                                              std::uint32_t mapNumber) = 0;
            virtual void knockPlayerDown(PlayerRecord &player) = 0;
            virtual void calculateSecondaryStats(int user, std::uint8_t mode) = 0;
            virtual std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t ownerUser,
                                                  std::int32_t monsterNumber, std::int32_t argument5,
                                                  std::int32_t maximumActive, std::int32_t sourceUser,
                                                  std::int32_t argument8, bool fromSpell) = 0;
            virtual void removeItemFromRoom(std::uint32_t room, std::uint32_t map, std::uint32_t itemNumber) = 0;
            virtual void updateSelectedRoomUserStats() = 0;
    };

    // Exported monster_cast_area at 00426398. Return two means at least one
    // selected player died, one means the attempt was consumed, and zero is an
    // invalid cast or failed duration application.
    int monster_cast_area(MonsterRecord *caster, const KnownMonsterRecord *known, int attackProfile,
                          std::uint32_t explicitSpellId, std::int32_t castLevel, MonsterAreaCastRuntime &runtime);

    // Recovered semantic name for FUN_00429a7c. The native second parameter is an
    // unused known-monster pointer and is omitted from this source-level form.
    class MonsterSelfCastCallbacks
    {
        public:
            virtual ~MonsterSelfCastCallbacks() = default;
            virtual void beforeDurationInsert(MonsterRecord &caster, const SpellRecord &spell, std::int16_t rounds,
                                              std::int32_t value) = 0;
    };

    void cast_monster_spell_on_self(MonsterRecord &caster, const SpellRecord &spell, std::uint8_t castLevel,
                                    MonsterCastingRuntime &runtime, MonsterSelfCastCallbacks *callbacks = nullptr);

    // Recovered semantic name for FUN_00429bca.
    class MonsterSpellDispatchCallbacks
    {
        public:
            virtual ~MonsterSpellDispatchCallbacks() = default;
            virtual void castSelf(MonsterRecord &caster, const SpellRecord &spell, std::uint8_t level) = 0;
    };

    void dispatch_monster_spell(std::uint32_t spellId, std::uint8_t castLevel, const KnownMonsterRecord &known,
                                MonsterRecord &caster, int targetUser, const void *target, SpellRecords &spells,
                                MonsterCastingRuntime &runtime, MonsterSpellDispatchCallbacks *callbacks = nullptr);

    // Recovered semantic name for FUN_00429c70.
    void select_random_monster_spell(const KnownMonsterRecord *known, MonsterRecord *caster, int targetUser,
                                     const void *target, SpellRecords &spells, MonsterCastingRuntime &runtime,
                                     MonsterSpellDispatchCallbacks *callbacks = nullptr);

} // namespace wccmmud
