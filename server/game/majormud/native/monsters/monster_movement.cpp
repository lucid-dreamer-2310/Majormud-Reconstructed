#include "monster_movement.hpp"
#include "direction_aliases.hpp"

#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {
        constexpr int opposite[]{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};
        constexpr std::string_view promptPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[1;33m| \b \b \b \b]";
        constexpr std::string_view greenPrefix = "\x1b[[\x1b[0;32m| \b \b \b \b]";

        void appendDeparture(const MonsterRecord &monster, int direction, MonsterMoveRuntime &runtime)
        {
            runtime.append(promptPrefix);
            std::string text = monster.name;
            text += greenPrefix;
            if (direction == 8)
            {
                text += " just left upwards.\r";
            }
            else if (direction == 9)
            {
                text += " just left downwards.\r";
            }
            else
            {
                text += " just left to the ";
                text += direction_name(direction);
                text += ".\r";
            }
            runtime.append(text);
        }

        void appendArrival(const MonsterRecord &monster, int enteringFrom, bool directedUserCopy,
                           MonsterMoveRuntime &runtime)
        {
            runtime.append(promptPrefix);
            std::string text = monster.name;
            text += greenPrefix;
            if (enteringFrom == 8)
            {
                text += " moves into the room from above.\r";
            }
            else if (enteringFrom == 9)
            {
                text += " moves into the room from below.\r";
            }
            else
            {
                // The second native copy contains this literal missing word.
                text += directedUserCopy ? " moves into the from the " : " moves into the room from the ";
                text += direction_name(enteringFrom);
                text += ".\r";
            }
            runtime.append(text);
        }

        bool roomAllowsMonster(const RoomRecord &destination, const RoomRecord &source, const MonsterRecord &monster,
                               int direction)
        {
            const auto kind = monster.kindAt12C;
            return static_cast<std::uint32_t>(destination.generatorOwnerAt560) ==
                       static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(kind))) ||
                   (kind == 0x25 && destination.flagsAt564 == 0 && destination.roomType != 5) || kind == 0x26 ||
                   (kind == 5 && (destination.flagsAt564 & 2u) != 0 && source.exitTypes[direction] != 0x13);
        }

        bool exitAllowsMonster(const RoomRecord &source, MonsterRecord &monster, int direction,
                               MonsterMoveRuntime &runtime)
        {
            const auto type = source.exitTypes[direction];
            const auto state = source.exitStates[direction];
            const auto value = source.exitParameters[direction];
            switch (type)
            {
            case 1:
            case 3:
            case 4:
            case 6:
            case 8:
            case 12:
                return false;
            case 2:
                return state == 0 || monster.kindAt12C == 0x26;
            case 7:
            case 11:
                return value == 0 || monster.kindAt12C == 5 || monster.kindAt12C == 0x26;
            case 9:
            case 24:
                if (state == 0 || state == 2 || state == 3)
                {
                    const auto damage = static_cast<std::int16_t>(
                        runtime.genrdn(static_cast<std::int32_t>(value >> 1), static_cast<std::int32_t>(value + 1)));
                    monster.currentHealthAt18 = static_cast<std::int16_t>(
                        static_cast<std::uint16_t>(monster.currentHealthAt18) - static_cast<std::uint16_t>(damage));
                    if (type == 24 && monster.currentHealthAt18 < 0)
                    {
                        monster.currentHealthAt18 = 0;
                    }
                }
                return true;
            default:
                return true;
            }
        }
    } // namespace

    std::uint8_t move_monster(std::uint32_t monsterNumber, int direction, int notifiedUser, bool followerMove,
                              MonsterMoveRuntime &runtime)
    {
        auto *monster = runtime.mutableMonster(monsterNumber);
        if (!monster)
        {
            return 2;
        }
        const auto *known = runtime.get_known_monster_data(monster->templateId);
        if (!known || direction < 0 || direction >= 10)
        {
            return 0;
        }

        if (monster_has_ability(0x4a, 0, *monster, known, runtime, runtime, runtime))
        {
            return 0;
        }
        if (monster_has_ability(0x44, 0, *monster, known, runtime, runtime, runtime) && runtime.genrdn(0, 100) < 50)
        {
            return 0;
        }

        if ((monster->flagsAt128 & 8u) != 0)
        {
            monster->dazeRoundsAt168 =
                static_cast<std::int16_t>(static_cast<std::uint16_t>(monster->dazeRoundsAt168) - 1u);
            if (monster->dazeRoundsAt168 < 1)
            {
                monster->flagsAt128 &= ~8u;
            }
            monster->dirty = 1;
            return 0;
        }

        const auto originalRoom = monster->roomNumber;
        const auto originalMap = monster->mapNumber;
        if (!followerMove && (monster->movementRoleAt148 == 1 || monster->movementRoleAt148 == 2))
        {
            const auto *room = runtime.get_room_data(originalRoom, originalMap);
            if (!room)
            {
                return 0;
            }
            const auto group = known->followGroupAt6C;
            const auto level = known->levelAt58;
            for (const auto otherId : room->monsterIds)
            {
                if (otherId == 0 || otherId == monsterNumber)
                {
                    continue;
                }
                const auto *other = runtime.get_monster_data(otherId);
                if (!other || other->movementRoleAt148 != 1 ||
                    (monster->movementRoleAt148 == 1 && level >= other->levelAt08))
                {
                    continue;
                }
                const auto *otherKnown = runtime.get_known_monster_data(other->templateId);
                if (otherKnown && otherKnown->followGroupAt6C == group)
                {
                    return 0;
                }
            }
            // The native cache is queried again after scanning other monsters.
            monster = runtime.mutableMonster(monsterNumber);
            if (!monster)
            {
                return 0;
            }
            known = runtime.get_known_monster_data(monster->templateId);
            if (!known)
            {
                return 0;
            }
        }

        if (monster->movementRoleAt148 == 3)
        {
            return 0;
        }
        auto *source = runtime.get_room_data(monster->roomNumber, monster->mapNumber);
        if (!source || source->exitRooms[direction] == 0)
        {
            return 0;
        }
        const auto destinationNumber = source->exitRooms[direction];
        auto *destination = runtime.get_room_data(destinationNumber, monster->mapNumber);
        if (!destination || !roomAllowsMonster(*destination, *source, *monster, direction) ||
            !exitAllowsMonster(*source, *monster, direction, runtime))
        {
            return 0;
        }

        monster->dirty = 1;
        monster->slowStateAt132 = static_cast<std::uint16_t>(direction);
        if (take_monster_from_room(source, monster->roomNumber, monster->mapNumber, monsterNumber, runtime) == -1)
        {
            return 0;
        }
        if (add_monster_to_room(destination, destinationNumber, monster->mapNumber, monsterNumber, runtime) == -1)
        {
            add_monster_to_room(source, monster->roomNumber, monster->mapNumber, monsterNumber, runtime);
            return 0;
        }

        appendDeparture(*monster, direction, runtime);
        runtime.tell_room(monster->mapNumber, monster->roomNumber, notifiedUser, -1, 0, 1, 1, 0xff);
        monster->roomNumber = destinationNumber;
        std::memmove(monster->previousRoomsAt38 + 1, monster->previousRoomsAt38,
                     9 * sizeof(monster->previousRoomsAt38[0]));
        monster->previousRoomsAt38[0] = destinationNumber;

        const int enteringFrom = opposite[direction];
        appendArrival(*monster, enteringFrom, false, runtime);
        if (notifiedUser == -1)
        {
            runtime.tell_room(monster->mapNumber, monster->roomNumber, -1, -1, 0, 1, 1, 0xff);
        }
        else
        {
            runtime.tell_user(notifiedUser);
            appendArrival(*monster, enteringFrom, true, runtime);
            runtime.tell_room(monster->mapNumber, monster->roomNumber, notifiedUser, -1, 0, 1, 1, 0xff);
        }
        display_entry_movement(enteringFrom, destinationNumber, source->mapNumber, runtime, runtime);

        if (!followerMove && monster->movementRoleAt148 == 1)
        {
            auto *oldRoom = runtime.get_room_data(originalRoom, originalMap);
            if (!oldRoom)
            {
                return 1;
            }
            const auto group = known->followGroupAt6C;
            const auto leaderLevel = known->levelAt58;
            int moved = 0;
            // TODO: native behavior: 004259e8 overwrites [ebp-10] for every
            // eligible template lookup, even a different group. 00425a38 reads
            // that template's limit on the next iteration, not the leader's.
            // A missing template leaves a null pointer for that next read.
            for (int slot = 0; slot < 15 && moved < known->maximumFollowersAtAC; ++slot)
            {
                const auto followerId = oldRoom->monsterIds[slot];
                if (followerId == 0)
                {
                    continue;
                }
                const auto *follower = runtime.get_monster_data(followerId);
                if (!follower || (follower->movementRoleAt148 != 2 &&
                                  !(follower->movementRoleAt148 == 1 && follower->levelAt08 < leaderLevel)))
                {
                    continue;
                }
                known = runtime.get_known_monster_data(follower->templateId);
                if (!known || known->followGroupAt6C != group)
                {
                    continue;
                }
                ++moved; // Native counts eligible followers even if movement fails.
                move_monster(followerId, direction, notifiedUser, true, runtime);
                oldRoom = runtime.get_room_data(originalRoom, originalMap);
                if (!oldRoom)
                {
                    return 1;
                }
            }
        }
        return 1;
    }

} // namespace wccmmud
