#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

namespace wccmmud
{

    bool worn_item_has_ability(const PlayerRecord *player, std::uint16_t spellNumber, ItemRecords &items);

    bool monster_accepts_weapon_attack(const PlayerRecord &attacker, const MonsterRecord *monster,
                                       const KnownMonsterRecord *known, MonsterRecords &monsters, SpellRecords &spells,
                                       ItemRecords &items);

    bool monster_accepts_spell_attack(const MonsterRecord *monster, const KnownMonsterRecord *known,
                                      const SpellRecord *spell, MonsterRecords &monsters, SpellRecords &spells,
                                      ItemRecords &items);

    bool monster_can_target_player(const PlayerRecord *player, std::uint32_t room, std::uint32_t map,
                                   const MonsterRecord &monster, MonsterRecords &monsters, SpellRecords &spells,
                                   ItemRecords &items);

    // Recovered semantic name for FUN_0046c417. The configured value is option 57
    // and may be -1 to disable ordinary hostile player targeting.
    bool hostile_player_target_allowed(const PlayerRecord &attacker, const PlayerRecord &target, int attackerUser,
                                       int targetUser, std::int32_t maximumLevelDifference,
                                       const EvilEntry *evilEntries);

    // Shared adapters used by the spell target validators. The original methods
    // read all of these services from process globals and cache families.
    class TargetValidationRuntime : public GameSessions,
                                    public PlayerRecords,
                                    public RoomRecords,
                                    public MonsterRecords,
                                    public SpellRecords,
                                    public RaceRecords,
                                    public ClassRecords,
                                    public ItemRecords,
                                    public TextPrimitives,
                                    public RandomSource,
                                    public BufferedGameOutput
    {
        public:
            virtual bool shouldGiveEvil(int casterUser, int targetUser) = 0;
            virtual std::int32_t maximumHostileLevelDifference() const = 0;
            virtual const EvilEntry *evilEntries() const = 0;
            virtual bool allowTypeFiveRoomTargeting() const = 0;
            virtual bool privilegedUser(int user) const = 0;
            virtual MonsterRecord *get_monster_data_for_update(std::uint32_t number) = 0;
    };

    bool is_valid_target(const SpellRecord *spell, const PlayerRecord *caster, const PlayerRecord *target,
                         int casterUser, int targetUser, bool *givesEvil, TargetValidationRuntime &runtime);

    // ownedByOther is the semantic meaning of the DLL's fourth output parameter:
    // state 0/4 with a nonmatching owner name sets it.
    bool is_valid_monster_target(const SpellRecord *spell, const PlayerRecord *caster, std::uint32_t monsterNumber,
                                 bool *ownedByOther, TargetValidationRuntime &runtime);

    int count_valid_targets(const SpellRecord *spell, PlayerRecord &caster, int *playerCount, int *monsterCount,
                            int casterUser, std::uint8_t *resultFlags, TargetValidationRuntime &runtime);

    int monster_count_valid_targets(const SpellRecord *spell, const MonsterRecord *caster, int *playerCount,
                                    int *monsterCount, TargetValidationRuntime &runtime);

    class EvilWarningRuntime : public TargetValidationRuntime
    {
        public:
            virtual bool addEvilPoints(int user, int otherUser, std::int32_t points, std::int32_t reason,
                                       bool option) = 0;
    };

    bool add_evil_warnings_to_room(const SpellRecord *spell, int casterUser, bool warningAlreadyAdded,
                                   EvilWarningRuntime &runtime);

} // namespace wccmmud
