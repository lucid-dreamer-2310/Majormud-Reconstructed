#pragma once

#include "spell_effect_methods.hpp"

#include "spell_destination_state.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    using PlayerTargetCastState = SpellDestinationState;

    struct PlayerTargetCastSettings
    {
            std::uint8_t combatRoomPolicy = 0;     // 004906c9
            bool arenaCombatExemption = false;     // 004790e8
            std::int32_t deathHealthThreshold = 0; // 00482cf0
    };

    // Record/cache services and host operations used by 00444712. A non-null
    // input spell is caller-owned through return; normal native callers use a
    // distinct checked-out 0x104-byte copy. Null input remains an admitted error path.
    // Native callbacks retain their original side effects and call ordering.
    // Record/cache pointers stay address-live across callbacks, but their contents
    // may change through reentrancy or slot replacement. Read again where native does.
    class PlayerTargetCastRuntime : public CastSpellApplicationRuntime,
                                    public PlayerRecords,
                                    public RoomRecords,
                                    public ClassRecords,
                                    public RaceRecords,
                                    public ItemRecords,
                                    public SpellRecords
    {
        public:
            virtual std::uint8_t diagnosticMode(int user) const = 0;
            virtual SpellToldFlags &spellToldFlags() = 0;
            virtual bool checkConfusion(int user, PlayerRecord &player) = 0;
            virtual void displayAutocombatBroken(int user, bool announce) = 0;
            virtual bool displayProtectedReason(const PlayerRecord &player) = 0;
            virtual bool hostilePlayerTargetAllowed(const PlayerRecord &caster, const PlayerRecord &target,
                                                    int casterUser, int targetUser) = 0;
            virtual bool addEvilPoints(int user, int targetUser, std::int32_t points, std::uint8_t timer,
                                       bool option) = 0;
            virtual void stopUsersExit(int user) = 0;
            virtual bool consumeSpellMaterialComponent(PlayerRecord &player, int user, const SpellRecord &spell,
                                                       std::uint32_t item) = 0;
            virtual std::uint8_t castNoTarget(const SpellRecord *spell, int user, std::uint8_t mode) = 0;
            virtual void tell_room(std::uint32_t map, std::uint32_t room, int casterUser, int targetUser, int argument5,
                                   std::uint8_t argument6, std::uint8_t argument7, std::uint8_t mask) = 0;
            virtual void btuclo(int user) = 0;
            virtual void btuinj(int user, int byte) = 0;
            virtual void transmitCurrentOutputBuffer(int user) = 0; // btuxmt(user, prfbuf)
            virtual void btucli(int user) = 0;
            virtual bool checkKillUser(PlayerRecord &player, int user) = 0;
            virtual void knockPlayerDown(int user, PlayerRecord &player) = 0; // 0043c91d
            virtual void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                              std::uint32_t targetMonster, std::uint32_t room, std::uint32_t map) = 0;
            virtual std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t owner,
                                                  std::int32_t number, std::int32_t argument5,
                                                  std::int32_t maximumActive, std::int32_t sourceUser,
                                                  std::int32_t argument8, bool fromSpell) = 0;
            virtual MonsterRecord *mutableMonsterData(std::uint32_t number) = 0;
            virtual void terminatePlayerSpell(int user, PlayerRecord &player, const SpellRecord *spell,
                                              std::int16_t value, bool expired) = 0;
            virtual void terminateFirstDurationSixSpell(int user, PlayerRecord &player) = 0;
            virtual void sillySpell(int user, const SpellRecord &spell, int mode) = 0;
            virtual void calculateSecondaryStats(int user, std::uint8_t mode) = 0;
            virtual void removeArmour(int user, const char *name, bool force) = 0;
            virtual void unequipApplyItemAbilities(int user, PlayerRecord &player, const ItemRecord &item) = 0;
            virtual bool removeInventoryItem(int user, std::uint32_t item, std::int32_t &uses,
                                             PlayerRecord *suppliedPlayer) = 0;
            virtual void removeRoomItem(std::uint32_t room, std::uint32_t map, std::uint32_t item) = 0;
            virtual void performTextBlockAsSpecialCommand(int user, std::int32_t block) = 0;
            virtual bool destinationMapAvailable(std::uint32_t map) = 0; // 00416e53
            virtual void stopFollowing(int user, int leader) = 0;
            virtual void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map,
                                       std::uint8_t skipEntryEffects) = 0; // 00416ae6
            virtual SpellRecord *allocateSpell(std::uint32_t number) = 0;
            virtual void freeSpell(SpellRecord *&spell) = 0;
            virtual std::string_view abilityName(std::uint16_t ability) const = 0;
    };

    // 00444712. Meaningful AL result: 0 rejected, 1 consumed/engaged, 2 target died.
    // Some native returns retain unspecified upper EAX bits; this API exposes AL.
    // Preserve both byte arguments through self-target and recursive delegation.
    std::uint8_t cast_user_target(const SpellRecord *spell, int casterUser, int targetUser, std::uint8_t mode,
                                  std::uint8_t announceAttack, AutocombatState &autocombat,
                                  PlayerTargetCastState &state, const PlayerTargetCastSettings &settings,
                                  PlayerTargetCastRuntime &runtime);

} // namespace wccmmud
