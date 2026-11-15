#pragma once

#include "world_runtime.hpp"

namespace wccmmud::runtime
{
    struct PlayerCommandHost;
    std::int16_t loadSharedPlayer(WorldRuntime &world, int user, RandomSource &random, PlayerCommandHost &host);

    bool performSharedSpecialCommand(WorldRuntime &world, int user, std::uint32_t block, const std::string &line,
                                     RandomSource &random, PlayerCommandHost &host, std::string &pendingOutput);

    // Share the caller's pending output and current input across action recursion.
    std::uint8_t performRoomMatchedAction(WorldRuntime &world, int user, std::string actions, RandomSource &random,
                                          PlayerCommandHost &host, std::string &output, InputMatcher &input);

    // Text-action roots lend their mutable record; preserve it through parsing.
    std::uint8_t performRoomMatchedActionBuffer(WorldRuntime &world, int user, char *actions, RandomSource &random,
                                                PlayerCommandHost &host, std::string &output, InputMatcher &input);

    // SYSOP JAIL runs the fixed native text block with the command's shared PRF.
    void executeSharedSysopJailText(WorldRuntime &world, int targetUser, RandomSource &random, PlayerCommandHost &host,
                                    std::string &pendingOutput);

    std::uint8_t castSharedNoTargetSpell(WorldRuntime &world, int user, const SpellRecord *spell, std::uint8_t mode,
                                         RandomSource &random, PlayerCommandHost &host);

    std::uint32_t handleSharedUseCommand(WorldRuntime &, PlayerRecord &, std::int32_t code, const std::string &line,
                                         RandomSource &, PlayerCommandHost &);

    std::uint32_t handleSharedCastCommand(WorldRuntime &, PlayerRecord &, std::uint32_t code, int offset,
                                          const std::string &line, RandomSource &, PlayerCommandHost &);
    std::uint8_t castSharedPlayerTargetSpell(WorldRuntime &, const SpellRecord *, int user, int target,
                                             std::uint8_t mode, std::uint8_t announce, RandomSource &,
                                             PlayerCommandHost &);
    bool castSharedMonsterTargetSpell(WorldRuntime &, const SpellRecord *, int user, std::uint32_t target, bool mode,
                                      RandomSource &, PlayerCommandHost &);

    // Monster-origin targeted and area casts retain caller output and shared state.
    int castSharedMonsterUserSpell(WorldRuntime &, MonsterRecord *, const KnownMonsterRecord *, int attackProfile,
                                   int targetUser, PlayerRecord *target, std::uint32_t spell, RandomSource &,
                                   PlayerCommandHost &, std::string &output);

    int castSharedMonsterAreaSpell(WorldRuntime &, MonsterRecord *, const KnownMonsterRecord *, int attackProfile,
                                   std::uint32_t spell, std::int32_t level, RandomSource &, PlayerCommandHost &,
                                   std::string &output);

    // Expiration owns the pending buffer; do not flush on return/unwinding.
    // Return this caster's death outcome (0/1/2), not the nested spell's success.
    int castSharedUpkeepSpellCopy(WorldRuntime &, int user, std::uint16_t spell, std::uint8_t mode, RandomSource &,
                                  PlayerCommandHost &, std::string &pendingOutput);

    void castRoomSpell(WorldRuntime &world, int user, std::uint16_t spell, RandomSource &random,
                       PlayerCommandHost &host);

    std::uint32_t handleRoomCommand(WorldRuntime &world, PlayerRecord &player, int code, const std::string &line,
                                    RandomSource &random, PlayerCommandHost &host);
    bool moveRoomUser(WorldRuntime &world, int user, std::int32_t direction, int mode, RandomSource &random,
                      PlayerCommandHost &host);
    bool sneakRoomUser(WorldRuntime &world, int user, std::int32_t direction, RandomSource &random,
                       PlayerCommandHost &host);
    bool dragRoomUser(WorldRuntime &world, int user, int draggedUser, std::int32_t direction, RandomSource &random,
                      PlayerCommandHost &host);
    void displayRoomUser(WorldRuntime &world, int user, std::uint8_t longDescription, RandomSource &random,
                         PlayerCommandHost &host);
    void displayRoomExits(WorldRuntime &world, int user, std::int32_t room, bool send, RandomSource &random,
                          PlayerCommandHost &host);
    void detachRoomUser(WorldRuntime &world, int user, RandomSource &random, PlayerCommandHost &host);
    void stopSharedFollowing(WorldRuntime &world, int leader, int follower, RandomSource &random,
                             PlayerCommandHost &host);
    void setSharedPlayerRoom(WorldRuntime &world, int user, std::uint32_t room, std::uint32_t map,
                             std::uint8_t skipEntryEffects, RandomSource &random, PlayerCommandHost &host);
} // namespace wccmmud::runtime
