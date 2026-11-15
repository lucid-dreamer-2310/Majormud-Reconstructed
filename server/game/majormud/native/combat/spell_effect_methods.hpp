#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"
#include "room_spell_message.hpp"
#include "target_filter_methods.hpp"

#include <cstdint>
#include <optional>
#include <stdexcept>

namespace wccmmud
{

    class MonsterSpellSuccessRuntime
    {
        public:
            virtual ~MonsterSpellSuccessRuntime() = default;
            virtual void monsterDisplaySpellSuccess(int user, const SpellRecord &spell, const MonsterRecord &caster,
                                                    const char *playerName, std::int32_t value) = 0;
    };

    class MonsterSpellDisplayRuntime : public BufferedGameOutput
    {
        public:
            virtual int terminalCount() const = 0;
            virtual void prfPrompt(int user) = 0;
            virtual void tell_room(std::uint32_t map, std::uint32_t room, int argument3, int argument4, int argument5,
                                   std::uint8_t argument6, std::uint8_t argument7, std::uint8_t argument8) = 0;
    };

    class PlayerSpellDisplayRuntime : public BufferedGameOutput, public PlayerRecords
    {
        public:
            // The DLL selects one of its blue (restorative) or red palette entries
            // using the receiving player's colour mode byte.
            virtual std::string_view spellColour(std::uint8_t colourMode, bool restorative) const = 0;
            virtual void prfPrompt(int user) = 0;
            virtual void tell_room(std::uint32_t map, std::uint32_t room, int casterUser, int targetUser, int argument5,
                                   std::uint8_t argument6, std::uint8_t argument7, std::uint8_t messageMask) = 0;
    };

    void display_spell_success(int casterUser, int targetUser, const SpellRecord *spell, const PlayerRecord *caster,
                               const char *targetName, std::int32_t value, SpellToldFlags &told, SpellRecords &spells,
                               MessageCache &messages, PlayerSpellDisplayRuntime &runtime);

    void monster_display_spell_success(int targetUser, const SpellRecord &spell, const MonsterRecord &caster,
                                       const char *targetName, std::int32_t value, SpellRecords &spells,
                                       MessageCache &messages, MonsterSpellDisplayRuntime &runtime);

    int monster_add_cast_spell_to_user(int user, std::uint32_t spellNumber, std::int16_t rounds, std::int32_t value,
                                       const SpellRecord *spell, const MonsterRecord *caster, bool replaceWithStronger,
                                       PlayerRecords &players, MonsterSpellSuccessRuntime &runtime);

    class MonsterRoomDurationRuntime : public GameSessions,
                                       public PlayerRecords,
                                       public SpellRecords,
                                       public UserAbilities,
                                       public MonsterSpellSuccessRuntime
    {
        public:
            // Verified child 00425ea6, separable so a check can record it; the default calls the production method.
            virtual int addCastSpellToUser(int user, std::uint32_t spellNumber, std::int16_t rounds, std::int32_t value,
                                           const SpellRecord *spell, const MonsterRecord *caster,
                                           bool replaceWithStronger)
            {
                return monster_add_cast_spell_to_user(user, spellNumber, rounds, value, spell, caster,
                                                      replaceWithStronger, *this, *this);
            }
    };

    bool monster_add_duration_spell_to_room(const SpellRecord *spell, std::int32_t baseValue,
                                            const MonsterRecord *caster, MonsterRoomDurationRuntime &runtime);

    int add_monster_active_spell(MonsterRecord *monster, const std::uint16_t *spellNumber, std::int16_t rounds,
                                 std::int16_t value);

    class CastSpellApplicationRuntime : public RandomSource, public UserAbilities, public BufferedGameOutput
    {
        public:
            virtual bool failureMessageAlreadyTold() const = 0;
            virtual void prfPrompt(int user) = 0;
            virtual void displaySpellSuccess(int casterUser, int targetUser, const SpellRecord &spell,
                                             const PlayerRecord *caster, const char *targetName,
                                             std::int32_t value) = 0;
    };

    int add_cast_spell_to_user(int targetUser, std::uint32_t spellNumber, std::int32_t rounds, std::int32_t value,
                               const SpellRecord *spell, int casterUser, const PlayerRecord *caster,
                               bool replaceExisting, PlayerRecords &players, CastSpellApplicationRuntime &runtime);
    int add_cast_spell_to_monster(std::uint32_t monsterNumber, std::uint32_t spellNumber, std::int32_t rounds,
                                  std::int32_t value, const SpellRecord *spell, int casterUser,
                                  const PlayerRecord *caster, MonsterRecords &monsters,
                                  CastSpellApplicationRuntime &runtime);

    class DurationSpellRuntime : public TargetValidationRuntime, public CastSpellApplicationRuntime
    {
        public:
            virtual bool debugSpellApplications(int casterUser) const = 0;

            // Children of add_duration_spell_to_room, separable so a check can record them; the defaults call the
            // production methods.
            virtual bool validTarget(const SpellRecord *spell, const PlayerRecord *caster, const PlayerRecord *target,
                                     int casterUser, int targetUser, bool *givesEvil)
            {
                return is_valid_target(spell, caster, target, casterUser, targetUser, givesEvil, *this);
            }

            virtual bool validMonsterTarget(const SpellRecord *spell, const PlayerRecord *caster,
                                            std::uint32_t monsterNumber, bool *ownedByOther)
            {
                return is_valid_monster_target(spell, caster, monsterNumber, ownedByOther, *this);
            }

            virtual std::int32_t spellRandomModifier(const SpellRecord &spell, const PlayerRecord *player)
            {
                return get_spell_random_modifier(spell, player, static_cast<UserAbilities &>(*this));
            }

            virtual std::int32_t monsterAbilityValue(std::uint32_t ability, std::uint32_t monsterNumber)
            {
                return get_monster_ability_value(ability, monsterNumber, nullptr, nullptr, *this, *this, *this);
            }

            virtual int addCastSpellToUser(int targetUser, std::uint32_t spellNumber, std::int32_t rounds,
                                           std::int32_t value, const SpellRecord *spell, int casterUser,
                                           const PlayerRecord *caster, bool replaceExisting)
            {
                return add_cast_spell_to_user(targetUser, spellNumber, rounds, value, spell, casterUser, caster,
                                              replaceExisting, static_cast<TargetValidationRuntime &>(*this),
                                              static_cast<CastSpellApplicationRuntime &>(*this));
            }

            virtual int addCastSpellToMonster(std::uint32_t monsterNumber, std::uint32_t spellNumber,
                                              std::int32_t rounds, std::int32_t value, const SpellRecord *spell,
                                              int casterUser, const PlayerRecord *caster)
            {
                return add_cast_spell_to_monster(monsterNumber, spellNumber, rounds, value, spell, casterUser, caster,
                                                 static_cast<TargetValidationRuntime &>(*this),
                                                 static_cast<CastSpellApplicationRuntime &>(*this));
            }
    };

    void add_duration_spell_to_room(const SpellRecord *spell, std::int32_t baseValue, int casterUser,
                                    DurationSpellRuntime &runtime);

    class PlayerSpellTerminationRuntime
    {
        public:
            virtual ~PlayerSpellTerminationRuntime() = default;
            virtual void terminatePlayerSpell(int user, PlayerRecord &player, const SpellRecord &spell,
                                              std::int16_t value, bool expired) = 0;
    };

    class RoomCastRuntime;
    void apply_room_spell_ability_to_user(int user, PlayerRecord &player, const SpellRecord &spell, int abilitySlot,
                                          std::int32_t value, RoomCastRuntime &runtime);

    class RoomCastRuntime : public PlayerRecords,
                            public SpellRecords,
                            public ItemRecords,
                            public UserAbilities,
                            public RandomSource,
                            public RoomSpellMessageOutput,
                            public PlayerSpellTerminationRuntime
    {
        public:
            // Children of room_cast_on_user, separable so a check can record them; the defaults call the production
            // methods (0043e3db, 0043f608 and the draft 00474811).
            virtual bool wornItemHasAbility(const PlayerRecord *player, std::uint16_t spellNumber)
            {
                return worn_item_has_ability(player, spellNumber, *this);
            }

            virtual std::int32_t spellRandomModifier(const SpellRecord &spell, const PlayerRecord *player)
            {
                return get_spell_random_modifier(spell, player, *this);
            }

            virtual void applyRoomSpellAbility(int user, PlayerRecord &player, const SpellRecord &spell,
                                               int abilitySlot, std::int32_t value)
            {
                apply_room_spell_ability_to_user(user, player, spell, abilitySlot, value, *this);
            }

            virtual bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *player) = 0;
            virtual bool roomAbilityDiagnostics(int user) const = 0;
            virtual void traceRoomAbility(int user, std::uint16_t ability, std::int32_t value) = 0;
            virtual void resetRoomAbilityState() = 0;
            virtual bool roomAbilityApplied() const = 0;
            virtual void setRoomAbilityApplied(bool applied) = 0;
            virtual MessageCache &roomMessageCache() = 0;
            // Equivalent to add_cast_spell_to_user with caster -1/null. The adapter
            // may forward to the reconstructed implementation at 0043eb53.
            virtual std::int32_t addRoomDurationSpell(int user, const SpellRecord &spell, std::int32_t value,
                                                      bool replaceExisting) = 0;
            virtual void knockPlayerDown(PlayerRecord &player) = 0;
            virtual std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t ownerUser,
                                                  std::int32_t monsterNumber, std::int32_t argument5,
                                                  std::int32_t maximumActive, std::int32_t sourceUser,
                                                  std::int32_t argument8, bool fromSpell) = 0;
            virtual MonsterRecord *mutableMonsterData(std::uint32_t number) = 0;
            virtual void removeArmour(int user, const char *name, bool force) = 0;
            virtual bool removeInventoryItem(int user, std::uint32_t item, std::int32_t &uses) = 0;
            virtual void calculateSecondaryStats(int user, std::uint8_t mode) = 0;
            virtual std::int32_t deathHealthThreshold() const = 0;
            virtual void transferRoomContents(std::uint32_t sourceRoom, std::uint32_t map,
                                              std::uint32_t destinationRoom) = 0;
            virtual void destroyRoomItem(std::uint32_t room, std::uint32_t map, std::uint32_t item) = 0;
            virtual void performTextBlockAsSpecialCommand(int user, std::int32_t block) = 0;
            virtual std::uint32_t pendingDestinationRoom() const = 0;
            virtual std::uint32_t pendingDestinationMap() const = 0;
            virtual void setPendingDestinationRoom(std::uint32_t room) = 0;
            virtual void setPendingDestinationMap(std::uint32_t map) = 0;
            virtual bool destinationMapAvailable(std::uint32_t map) = 0;
            virtual void stopFollowers(int leaderUser) = 0;
            virtual void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map, bool peeking) = 0;
    };

    // Recovered semantic name for FUN_00474811. Applies one of a room spell's
    // ten ability slots to a player and updates the shared per-cast state.
    void apply_room_spell_ability_to_user(int user, PlayerRecord &player, const SpellRecord &spell, int abilitySlot,
                                          std::int32_t value, RoomCastRuntime &runtime);

    void room_cast_on_user(int user, std::uint16_t spellNumber, RoomCastRuntime &runtime);

    // Unlike a supplied zero, absent entry-frame evidence cannot settle the native
    // read at EBP-0x10. Report it only when execution actually reaches that read.
    class RoomMonsterCastFrameUnavailable : public std::runtime_error
    {
        public:
            RoomMonsterCastFrameUnavailable()
                : std::runtime_error("room_cast_on_monster needs observed entry stack bytes at EBP-0x10")
            {
            }
    };

    class RoomMonsterCastRuntime : public MonsterRecords,
                                   public SpellRecords,
                                   public ItemRecords,
                                   public CastSpellApplicationRuntime
    {
        public:
            // The export does not initialize EBP-0x10 outside type 0..2 with modifier
            // 0,1,2,3,5,6. An observed value can be supplied by a caller/fixture.
            virtual std::optional<std::int32_t> roomMonsterEntryResistance() const
            {
                return std::nullopt;
            }

            virtual bool roomMonsterAbilityApplied() const = 0;
            virtual void setRoomMonsterAbilityApplied(bool applied) = 0;
            virtual bool checkKillMonster(MonsterRecord &monster, int killerUser) = 0;
            virtual void killAutocombatAgainstMonster(std::uint32_t monsterNumber) = 0;
            // Verified children, separable so a check can record them; the defaults call the production methods.
            virtual std::int32_t monsterAbilityValue(std::uint32_t ability, const MonsterRecord &monster,
                                                     const KnownMonsterRecord *known);
            virtual bool monsterHasAbility(std::uint32_t ability, const MonsterRecord &monster,
                                           const KnownMonsterRecord *known);
            virtual int addCastSpellToMonster(std::uint32_t monsterNumber, std::uint32_t spellNumber,
                                              std::int32_t rounds, std::int32_t value, const SpellRecord *spell);
    };

    void room_cast_on_monster(std::uint32_t monsterNumber, std::uint16_t spellNumber, RoomMonsterCastRuntime &runtime);

    int add_cast_spell_to_user(int targetUser, std::uint32_t spellNumber, std::int32_t rounds, std::int32_t value,
                               const SpellRecord *spell, int casterUser, const PlayerRecord *caster,
                               bool replaceExisting, PlayerRecords &players, CastSpellApplicationRuntime &runtime);
    int add_cast_spell_to_monster(std::uint32_t monsterNumber, std::uint32_t spellNumber, std::int32_t rounds,
                                  std::int32_t value, const SpellRecord *spell, int casterUser,
                                  const PlayerRecord *caster, MonsterRecords &monsters,
                                  CastSpellApplicationRuntime &runtime);

    void terminate_first_duration_six_spell(int user, PlayerRecord *player, SpellRecords &spells,
                                            PlayerSpellTerminationRuntime &runtime);

    void perform_spell_termination_monster_upkeep(MonsterRecord *monster, const SpellRecord *spell,
                                                  std::int16_t defaultValue);

    class SpellUpkeepRuntime : public RandomSource
    {
        public:
            virtual void appendSpellTerminationText(std::string_view text) = 0;
            virtual void prfPrompt(int user) = 0;
            virtual void tellUser(int user) = 0;
            // Damage branches 00449d52/00449da5 call 0043c91d(-1, suppliedPlayer).
            virtual void knockPlayerDown(PlayerRecord &player) = 0;
            virtual std::int32_t pickValidRandomDirection(std::uint32_t map, std::uint32_t room) = 0;
            virtual void moveUser(int user, std::uint32_t direction, std::int32_t mode) = 0;
            virtual void moveMonster(std::uint32_t monster, std::int32_t direction, int target, bool option) = 0;
            virtual void displaySpellTermination(int user, const SpellRecord &spell, std::uint32_t message) = 0;
            virtual void castNoTargetSpellCopy(std::uint16_t spell, int user, std::uint8_t mode) = 0;
            virtual void calculateSecondaryStats(int user, std::uint8_t mode) = 0;
    };

    void perform_routine_spell_player_upkeep(int user, PlayerRecord *player, const SpellRecord *spell,
                                             std::int32_t defaultValue, SpellUpkeepRuntime &runtime);
    void perform_spell_termination_player_upkeep(int user, PlayerRecord *player, const SpellRecord *spell,
                                                 std::int32_t defaultValue, bool expired, SpellUpkeepRuntime &runtime);
    void perform_routine_spell_monster_upkeep(MonsterRecord *monster, const SpellRecord *spell,
                                              std::int32_t defaultValue, SpellUpkeepRuntime &runtime);

    class UseItemTargetRuntime : public BufferedGameOutput, public PlayerRecords
    {
        public:
            virtual SpellRecord *allocateSpell(std::int32_t spellNumber) = 0;
            virtual void freeSpell(SpellRecord *&spell) = 0;
            virtual bool userCanUseSpell(const PlayerRecord &player, const SpellRecord &spell) = 0;
            virtual std::uint32_t castItemTarget(SpellRecord &spell, int user, std::uint32_t item, bool fromItem) = 0;
    };

    std::uint32_t use_item_target(const ItemRecord *sourceItem, int user, std::uint32_t targetItem, ItemRecords &items,
                                  UseItemTargetRuntime &runtime);

    class UseMonsterTargetRuntime : public BufferedGameOutput,
                                    public PlayerRecords,
                                    public MonsterRecords,
                                    public RandomSource
    {
        public:
            virtual bool diagnosticsEnabled(int user) const = 0;
            virtual SpellRecord *allocateSpell(std::int32_t spellNumber) = 0;
            virtual void freeSpell(SpellRecord *&spell) = 0;
            virtual bool userCanUseSpell(const PlayerRecord &player, const SpellRecord &spell) = 0;
            virtual bool castMonsterTarget(SpellRecord &spell, int user, std::uint32_t monsterNumber,
                                           bool fromItem) = 0;
    };

    bool use_monster_target(const ItemRecord *sourceItem, int user, std::uint32_t monsterNumber,
                            std::int32_t actionType, UseMonsterTargetRuntime &runtime);

    class UsePlayerTargetRuntime : public BufferedGameOutput, public PlayerRecords, public RandomSource
    {
        public:
            virtual bool diagnosticsEnabled(int user) const = 0;
            virtual void prfPrompt(int user) = 0;
            virtual SpellRecord *allocateSpell(std::int32_t spellNumber) = 0;
            virtual void freeSpell(SpellRecord *&spell) = 0;
            virtual bool userCanUseSpell(const PlayerRecord &player, const SpellRecord &spell) = 0;
            virtual std::uint8_t castUserTarget(SpellRecord &spell, int user, int targetUser, bool fromItem,
                                                bool display) = 0;
    };

    std::uint8_t use_player_target(const ItemRecord *sourceItem, int user, int targetUser, std::int32_t actionType,
                                   UsePlayerTargetRuntime &runtime);

} // namespace wccmmud
