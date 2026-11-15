#pragma once

#include "player_command_runtime.hpp"
#include <memory>

namespace wccmmud::runtime
{

    // Initialized DLL globals; original references contain no runtime writes.
    inline constexpr std::int32_t nativeCombatRatingPenalty = 35; // DWORD 00482d28
    inline constexpr std::uint16_t nativeCombatDazeRounds = 15;   // WORD 00482d24

    void resolveUserPlayerCombat(WorldRuntime &, RandomSource &, AttackCommandState &, PlayerCommandHost &, int user,
                                 int target, bool announce);

    // A whole room/cast operation owns these services so a retired monster
    // remains addressable by already-held native pointers until that operation ends.
    class SpellCombatServices
    {
        public:
            virtual ~SpellCombatServices() = default;
            virtual const MonsterRecord *get_monster_data(std::uint32_t) = 0;
            virtual MonsterRecord *getMonsterForUpdate(std::uint32_t) = 0;
            virtual std::uint32_t checkKillUser(PlayerRecord &, int) = 0;
            // Retain an earlier rescue/deletion even if a later check sees restored HP.
            virtual std::uint32_t playerDeathResult(int) const = 0;
            virtual bool checkKillMonster(MonsterRecord &, int) = 0;
            virtual void distributeExperience(int, std::uint32_t, int, std::uint32_t, std::uint32_t, std::uint32_t) = 0;
            virtual void killAutocombatAgainstMonster(std::uint32_t) = 0;
    };

    std::unique_ptr<SpellCombatServices> makeSpellCombatServices(WorldRuntime &, RandomSource &, PlayerCommandHost &,
                                                                 std::string &output);

    // Called by movement's native free-attack callback; output stays with movement.
    int resolveMonsterUserCombat(WorldRuntime &, RandomSource &, AttackCommandState &, PlayerCommandHost &,
                                 std::uint32_t monsterNumber, int targetUser, std::string &output);

    // Called by monster aggression and owned-monster autocombat. The native
    // method receives active-monster numbers for both arguments, not templates.
    int resolveMonsterMonsterCombat(WorldRuntime &, RandomSource &, PlayerCommandHost &, std::uint32_t attackerNumber,
                                    std::uint32_t defenderNumber, std::string &output);

    void resolveUserMonsterCombat(WorldRuntime &world, RandomSource &random, AttackCommandState &attack,
                                  PlayerCommandHost &host, int user, std::uint32_t monsterNumber);

    // SYSOP VALUES uses the same live fighter-construction services as combat,
    // while retaining its diagnostic attack selectors and current-user delivery.
    void displaySharedAttackValues(WorldRuntime &world, int target, AttackCommandState &attack, RandomSource &random,
                                   PlayerCommandHost &host, std::string &output);

} // namespace wccmmud::runtime
