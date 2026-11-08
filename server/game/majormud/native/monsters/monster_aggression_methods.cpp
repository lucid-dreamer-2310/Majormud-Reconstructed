#include "monster_aggression_methods.hpp"

#include "related_methods.hpp"

#include <cstring>

namespace wccmmud
{

namespace
{

std::int32_t wrappingThreshold(std::int32_t base, std::int32_t counter)
{
    const auto bits = static_cast<std::uint32_t>(base) - static_cast<std::uint32_t>(counter) * 5u;
    std::int32_t result = 0;
    std::memcpy(&result, &bits, sizeof result);
    return result;
}

void incrementTargetCounter(PlayerRecord &player)
{
    const auto bits = static_cast<std::uint32_t>(player.sneakBlockAt6F0) + 1u;
    std::memcpy(&player.sneakBlockAt6F0, &bits, sizeof bits);
}

bool canTarget(PlayerRecord *player, std::uint32_t room, std::uint32_t map, MonsterRecord &monster,
               MonsterAggressionRuntime &runtime)
{
    return monster_can_target_player(player, room, map, monster, runtime, runtime, runtime);
}

void attackPlayer(MonsterRecord &monster, int user, PlayerRecord &player, MonsterAggressionRuntime &runtime)
{
    incrementTargetCounter(player);
    runtime.attackMonsterUser(monster.number, user);
}

void attackOrdinaryUnownedMonster(MonsterRecord &monster, std::uint32_t room, std::uint32_t map,
                                  const std::vector<std::uint8_t> &shuffledUsers, AutocombatState &combat,
                                  MonsterAggressionRuntime &runtime)
{
    if (monster.stateAt106 == 4 || monster.stateAt106 == 0 || monster.stateAt106 == 3)
    {
        return;
    }

    bool attacked = false;
    int fallbackUser = -1;
    for (int order = 0; !attacked && order < runtime.terminalCount(); ++order)
    {
        const int user = shuffledUsers[static_cast<std::size_t>(order)];
        if (!is_active_game_user(user, runtime))
        {
            continue;
        }
        auto *player = runtime.get_player(user);
        if (!canTarget(player, room, map, monster, runtime))
        {
            continue;
        }

        bool eligible = true;
        if (monster.stateAt106 == 6 && player->legalScore > 39 &&
            !is_combatting_monster(user, static_cast<int>(monster.number), combat))
        {
            eligible = false;
        }
        if (!eligible)
        {
            continue;
        }

        fallbackUser = user;
        if (runtime.genrdn(0, 100) < wrappingThreshold(50, player->sneakBlockAt6F0))
        {
            attackPlayer(monster, user, *player, runtime);
            attacked = true;
        }
    }

    if (!attacked && fallbackUser != -1)
    {
        auto *player = runtime.get_player(fallbackUser);
        if (player)
        {
            attackPlayer(monster, fallbackUser, *player, runtime);
        }
    }
}

void attackKindFiveUnownedMonster(MonsterRecord &monster, std::uint32_t room, std::uint32_t map,
                                  const std::vector<std::uint8_t> &shuffledUsers, AutocombatState &combat,
                                  MonsterAggressionRuntime &runtime)
{
    bool attacked = false;
    for (int order = 0; !attacked && order < runtime.terminalCount(); ++order)
    {
        const int user = shuffledUsers[static_cast<std::size_t>(order)];
        if (!is_active_game_user(user, runtime))
        {
            continue;
        }
        auto *player = runtime.get_player(user);
        if (!canTarget(player, room, map, monster, runtime))
        {
            continue;
        }

        bool shouldAttack = is_combatting_monster(user, static_cast<int>(monster.number), combat);
        if (!shouldAttack && monster.stateAt106 == 6)
        {
            if (player->legalScore < 40)
            {
                if (runtime.genrdn(0, 100) < wrappingThreshold(100, player->sneakBlockAt6F0))
                {
                    shouldAttack = true;
                }
            }
            else
            {
                // Native repeats this query but leaves shouldAttack false even
                // if the second call observes a true result.
                if (!is_combatting_monster(user, static_cast<int>(monster.number), combat))
                {
                    shouldAttack = false;
                }
            }
        }
        else if (!shouldAttack && player->legalScore > 39)
        {
            if (runtime.genrdn(0, 100) < wrappingThreshold(100, player->sneakBlockAt6F0))
            {
                shouldAttack = true;
            }
        }

        if (shouldAttack)
        {
            attackPlayer(monster, user, *player, runtime);
            attacked = true;
        }
    }
}

void processUnownedMonster(MonsterRecord &monster, std::uint32_t room, std::uint32_t map,
                           const std::vector<std::uint8_t> &shuffledUsers, AutocombatState &combat,
                           MonsterAggressionRuntime &runtime)
{
    if (monster.travelDestinationAt88 != 0)
    {
        const auto direction = dir_monster_travelling_coord(monster.travelDestinationAt88, monster.roomNumber,
                                                            monster.mapNumber, runtime, runtime);
        if (direction == -1)
        {
            if (monster.attackBlockAt116 == 0)
            {
                runtime.attackMonsterMonster(monster.number, monster.travelDestinationAt88);
            }
        }
        else if (!runtime.checkMonsterConfusion(monster))
        {
            runtime.moveMonster(monster.number, direction, -1, false);
        }
        return;
    }

    if (monster.kindAt12C == 5)
    {
        attackKindFiveUnownedMonster(monster, room, map, shuffledUsers, combat, runtime);
    }
    else
    {
        attackOrdinaryUnownedMonster(monster, room, map, shuffledUsers, combat, runtime);
    }
}

void processOwnedMonster(MonsterRecord &monster, int ownerUser, std::uint32_t room, std::uint32_t map,
                         const std::vector<std::uint8_t> &shuffledUsers, AutocombatState &combat,
                         MonsterAggressionRuntime &runtime)
{
    if (monster.attackBlockAt116 == 0)
    {
        auto *owner = runtime.get_player(ownerUser);
        if (canTarget(owner, room, map, monster, runtime))
        {
            attackPlayer(monster, ownerUser, *owner, runtime);
        }
        return;
    }

    if (monster.kindAt12C == 5)
    {
        for (int order = 0; order < runtime.terminalCount(); ++order)
        {
            const int user = shuffledUsers[static_cast<std::size_t>(order)];
            if (user == ownerUser || !is_active_game_user(user, runtime))
            {
                continue;
            }
            auto *player = runtime.get_player(user);
            if (!canTarget(player, room, map, monster, runtime) || !is_inside_autocombat(user, combat) ||
                !is_combatting_user(user, ownerUser, combat))
            {
                continue;
            }
            attackPlayer(monster, user, *player, runtime);
            break;
        }
        return;
    }

    if ((monster.flagsAt128 & 1u) == 0)
    {
        if (monster.stateAt106 == 4 || monster.stateAt106 == 0 || monster.stateAt106 == 3)
        {
            return;
        }
        bool attacked = false;
        for (int order = 0; !attacked && order < runtime.terminalCount(); ++order)
        {
            const int user = shuffledUsers[static_cast<std::size_t>(order)];
            if (user == ownerUser || !is_active_game_user(user, runtime))
            {
                continue;
            }
            auto *player = runtime.get_player(user);
            if (!canTarget(player, room, map, monster, runtime))
            {
                continue;
            }
            attackPlayer(monster, user, *player, runtime);
            attacked = true;
        }
        return;
    }

    if (is_inside_autocombat(ownerUser, combat))
    {
        dispatch_monster_autocombat(ownerUser, monster, combat, runtime, runtime);
    }
}

} // namespace

// 00423863. The outer shuffled-user scan means a shared room can be visited
// more than once in one pass, exactly as in the DLL.
void update_monster_aggression(const std::vector<std::uint8_t> &shuffledUsers, AutocombatState &combat,
                               MonsterAggressionRuntime &runtime)
{
    for (int order = 0; order < runtime.terminalCount(); ++order)
    {
        const int currentUser = shuffledUsers[static_cast<std::size_t>(order)];
        if (!is_active_game_user(currentUser, runtime))
        {
            continue;
        }
        auto *currentPlayer = runtime.get_player(currentUser);
        if (!currentPlayer)
        {
            continue;
        }

        const auto roomNumber = currentPlayer->roomNumber;
        const auto mapNumber = currentPlayer->mapNumber;
        auto *room = runtime.get_room_data(roomNumber, mapNumber);
        bool stopRoom = false; // Native allocates this byte but never sets it.

        for (int slot = 0; room && slot < 15 && !stopRoom; ++slot)
        {
            if (room->roomNumber != roomNumber || room->mapNumber != mapNumber)
            {
                room = runtime.get_room_data(roomNumber, mapNumber);
            }

            // TODO: fix (native behavior): the refreshed pointer is
            // dereferenced without another null check.
            const auto monsterNumber = room->monsterIds[static_cast<std::size_t>(slot)];
            if (monsterNumber == 0)
            {
                continue;
            }
            auto *monster = runtime.getMonsterForUpdate(monsterNumber);
            if (!monster)
            {
                continue;
            }

            if (monster->ownerName[0] == '\0')
            {
                processUnownedMonster(*monster, roomNumber, mapNumber, shuffledUsers, combat, runtime);
                continue;
            }

            const int ownerUser = runtime.findUserByName(std::string_view(monster->ownerName), true);
            if (ownerUser != -1)
            {
                processOwnedMonster(*monster, ownerUser, roomNumber, mapNumber, shuffledUsers, combat, runtime);
            }
        }
    }
}

} // namespace wccmmud
