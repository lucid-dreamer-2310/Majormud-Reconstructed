#pragma once

#include "item_charge_methods.hpp"
#include "room_item_cleanup_methods.hpp"
#include "runtime_helpers.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    struct MonsterTargetCastSettings
    {
            std::uint8_t combatRoomPolicy = 0; // 004906c9; value 2 bypasses protection
            bool arenaCombatExemption = false; // 004790e8
    };

    // Native cast_monster_target reads most of the game through process globals.
    // This interface exposes the mutable or host-owned parts while record lookups,
    // material charges, active-spell insertion, and room-item removal reuse the
    // reconstructed implementations.
    class PlayerMonsterCastRuntime : public SpellComponentRuntime,
                                     public RoomItemCleanupRuntime,
                                     public MonsterRecords,
                                     public SpellRecords,
                                     public RaceRecords,
                                     public ClassRecords,
                                     public ItemRecords,
                                     public UserAbilities,
                                     public RandomSource,
                                     public LongTextOutput
    {
        public:
            virtual std::uint8_t diagnosticMode(int user) const = 0;
            virtual bool checkConfusion(int user, PlayerRecord &player) = 0;
            virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
            virtual SpellToldFlags &spellToldFlags() = 0;
            virtual MonsterRecord *getMonsterForUpdate(std::uint32_t number) = 0;
            virtual bool addEvilPoints(int user, int otherUser, std::int32_t points, std::uint8_t timer,
                                       bool option) = 0;
            // 00496983: shared writable storage, stable across callbacks; no copy.
            // Supply the native backing region for the original unbounded strcpy.
            virtual char *protectedMonsterNameBuffer() = 0;
            virtual bool failureMessageAlreadyTold() const = 0;
            virtual void displaySpellSuccess(int casterUser, int targetUser, const SpellRecord &spell,
                                             const PlayerRecord *caster, const char *targetName,
                                             std::int32_t value) = 0;
            virtual bool checkKillMonster(MonsterRecord &monster, int killerUser) = 0;
            virtual void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                              std::uint32_t targetMonster, std::uint32_t roomNumber,
                                              std::uint32_t mapNumber) = 0;
            virtual void killAutocombatAgainstMonster(std::uint32_t monsterNumber) = 0;
            virtual std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t ownerUser,
                                                  std::int32_t monsterNumber, std::int32_t argument5,
                                                  std::int32_t maximumActive, std::int32_t sourceUser,
                                                  std::int32_t argument8, bool fromSpell) = 0;
            virtual SpellRecord *allocateSpell(std::int32_t spellNumber) = 0;
            virtual void freeSpell(SpellRecord *&spell) = 0;
            virtual std::string_view abilityName(std::uint16_t ability) const = 0;
            virtual void internalError(std::string_view message, int user) = 0;
    };

    // 00447110. Resolves one player spell against a monster. Repeated attempts,
    // resource wrapping, ownership changes, and the original special-case effects
    // are intentionally retained.
    bool cast_monster_target(const SpellRecord *spell, int user, std::uint32_t monsterNumber, bool fromItem,
                             AutocombatState &autocombat, const MonsterTargetCastSettings &settings,
                             MessageCache &messages, RecordDatabase &database, PlayerMonsterCastRuntime &runtime);

} // namespace wccmmud
