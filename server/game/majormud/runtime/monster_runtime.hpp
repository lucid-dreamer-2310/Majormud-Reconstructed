#pragma once

#include <cstdint>
#include <memory>
#include "monster_aggression_methods.hpp"
#include "scheduler_methods.hpp"
#include <string>
#include <vector>

namespace wccmmud
{
    class RandomSource;
    struct KnownMonsterRecord;
    struct MonsterRecord;
    struct PlayerRecord;
    struct MonsterCreationState;
} // namespace wccmmud

namespace wccmmud::runtime
{
    class WorldRuntime;
    struct PlayerCommandHost;

    // The native wrappers share the existing services and process-owned state.
    std::unique_ptr<MonsterUpdateRuntime> makeWorldMonsterUpdateRuntime(WorldRuntime &, RandomSource &,
                                                                        PlayerCommandHost &, std::string &output);
    void runWorldSlowCallback(WorldRuntime &, RandomSource &, PlayerCommandHost &, BackgroundRuntime &,
                              const std::int32_t &delay, KickCallback self, std::string &output);
    void runWorldMonsterCreationCallback(WorldRuntime &, RandomSource &, PlayerCommandHost &, BackgroundRuntime &,
                                         const std::int32_t &delay, KickCallback self);

    // Reuse the existing monster combat/movement adapter in background callbacks.
    std::unique_ptr<MonsterAggressionRuntime>
    makeWorldMonsterAggressionRuntime(WorldRuntime &, RandomSource &, PlayerCommandHost &, std::string &output);

    // Native random room messages: shared shuffled order, RNG, text pool and output.
    void performWorldRandomEvent(WorldRuntime &, RandomSource &, PlayerCommandHost &,
                                 const std::vector<std::uint8_t> &shuffledUsers, std::string &output);

    enum class MonsterUpdateKind
    {
        slow,
        medium,
        fast
    };
    // beginPass calls the recovered start routine; false advances one pending slot.
    // Pending output remains with the caller across all three polling callbacks.
    void updateWorldMonsters(WorldRuntime &, MonsterUpdateKind, bool beginPass, RandomSource &, PlayerCommandHost &,
                             std::string &output);

    // Native cache-based retirement and owner-leave cleanup. Original methods
    // decide which monsters qualify; no active-ID scan or extra loot/drop pass.
    void retireWorldMonster(WorldRuntime &, MonsterRecord &, bool recordKillDate, PlayerCommandHost &);
    void dismissWorldUserAngels(WorldRuntime &, int user, PlayerCommandHost &);

    // Uses the caller's pending output exactly as native move_monster does.
    std::uint8_t moveWorldMonster(WorldRuntime &world, std::uint32_t monster, int direction, int notifiedUser,
                                  bool followerMove, RandomSource &random, PlayerCommandHost &host,
                                  std::string &output);

    // check_kill_monster dispatches level one with user -1 and a null target.
    void castWorldMonsterDeathSpell(WorldRuntime &, std::uint16_t spell, const KnownMonsterRecord &, MonsterRecord &,
                                    RandomSource &, PlayerCommandHost &, std::string &output);

    // Native post-attack selector; the target pointer and shared RNG/output survive
    // dispatch into self, targeted or area casting.
    void selectWorldMonsterSpell(WorldRuntime &, const KnownMonsterRecord &, MonsterRecord &, int targetUser,
                                 PlayerRecord &, RandomSource &, PlayerCommandHost &, std::string &output);

    // Host storage/output boundary for the unchanged native generator.
    std::uint32_t generateWorldMonster(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                       std::uint32_t room, std::uint32_t map, std::int32_t group,
                                       std::uint32_t explicitMonster, std::uint32_t minimum, std::uint32_t maximum,
                                       int sourceUser, std::uint8_t sourceFlag, bool bypassLimits);

    // Host callback for the original background_monster_create / create_monsters
    // pass. The native state and generation rules are unchanged.
    void createWorldMonsters(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                             MonsterCreationState &state);

    // The native background_energy pass runs this after monster energy refresh.
    void updateWorldMonsterAggression(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                      const std::vector<std::uint8_t> &shuffledUsers);
} // namespace wccmmud::runtime
