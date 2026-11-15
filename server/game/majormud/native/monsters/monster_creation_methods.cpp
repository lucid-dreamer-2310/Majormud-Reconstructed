#include "monster_creation_methods.hpp"

namespace wccmmud
{

    namespace
    {

        bool generateFromRoom(std::uint32_t roomNumber, std::uint32_t mapNumber, const RoomRecord &room,
                              MonsterCreationRuntime &runtime)
        {
            return runtime.generateMonster(roomNumber, mapNumber, room.generatorOwnerAt560,
                                           static_cast<std::int32_t>(room.generatorMonsterAt468),
                                           room.generatorArgumentAt462, room.levelOrGeneratorMaximumAt464, -1, 0,
                                           false) != 0;
        }

        std::int32_t countRoomMonsters(const RoomRecord &room)
        {
            std::int32_t count = 0;
            for (std::size_t slot = 0; slot < 15; ++slot)
            {
                if (room.monsterIds[slot] != 0)
                {
                    ++count;
                }
            }
            return count;
        }

        // Room type three repeatedly calls generate_monster. At count nine the DLL
        // makes one final call whose success is not added to the local count.
        void fillTypeThreeRoom(std::uint32_t roomNumber, std::uint32_t mapNumber, const RoomRecord &room,
                               std::int32_t &generated, MonsterCreationRuntime &runtime)
        {
            while (generateFromRoom(roomNumber, mapNumber, room, runtime) && generated < 9)
            {
                ++generated;
            }
        }

    } // namespace

    // 004232d3. This pass first examines active users' rooms, then follows up to
    // ten exits from each cached room. It stops a call after nine counted ordinary
    // generations and resumes from the native cursor value on the next call.
    void create_monsters(MonsterCreationState &state, MonsterCreationRuntime &runtime)
    {
        std::int32_t generated = 0;
        RoomRecord *room = nullptr;
        // Native local_1c is assigned in the user pass and carried unchanged into
        // the cached-room exit pass, even when a source entry has another map.
        std::uint32_t lastPlayerMap = 0;

        // The DLL clears only the room-number DWORD. Map and count bytes survive.
        for (auto &entry : state.rooms)
        {
            entry.roomNumber = 0;
        }

        std::int32_t user = state.nextUser;
        for (; user < runtime.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, runtime))
            {
                continue;
            }
            auto *player = runtime.get_player(user);
            if (!player)
            {
                continue;
            }

            std::int32_t monsterCount = 0;
            std::int32_t userCount = 0;
            std::int32_t cacheIndex = 0;
            const auto roomNumber = player->roomNumber;
            const auto mapNumber = player->mapNumber;
            lastPlayerMap = mapNumber;

            for (std::int32_t scan = 0; scan < runtime.terminalCount(); ++scan)
            {
                auto &entry = state.rooms[static_cast<std::size_t>(scan)];
                if (roomNumber == entry.roomNumber)
                {
                    monsterCount = entry.monsterCount;
                    userCount = entry.userCount;
                    room = runtime.get_room_data(entry.roomNumber, entry.mapNumber);
                    cacheIndex = scan;
                }
                else if (entry.roomNumber == 0)
                {
                    room = runtime.get_room_data(roomNumber, mapNumber);
                    cacheIndex = scan;
                    break;
                }
            }

            if (room && (room->roomType == 0 || room->roomType == 2))
            {
                if (userCount == 0)
                {
                    // The original adds to the count it may have read from a matching cache entry. That entry's user
                    // count is zero only when 256 users in one room wrap the byte, and then the monster count grows.
                    monsterCount += countRoomMonsters(*room);
                    for (std::int32_t candidate = 0; candidate < runtime.terminalCount(); ++candidate)
                    {
                        if (!is_active_game_user(candidate, runtime))
                        {
                            continue;
                        }
                        auto *candidatePlayer = runtime.get_player(candidate);
                        if (candidatePlayer && candidatePlayer->mapNumber == mapNumber &&
                            candidatePlayer->roomNumber == roomNumber)
                        {
                            ++userCount;
                        }
                    }

                    auto &entry = state.rooms[static_cast<std::size_t>(cacheIndex)];
                    entry.roomNumber = roomNumber;
                    entry.mapNumber = mapNumber;
                    entry.userCount = static_cast<std::uint8_t>(userCount);
                    entry.monsterCount = static_cast<std::uint8_t>(monsterCount);
                }

                const auto roll = runtime.genrdn(1, 100);
                if (monsterCount < 15)
                {
                    bool shouldGenerate = false;
                    if (monsterCount < userCount)
                    {
                        std::int32_t threshold = 5;
                        if (room->roomType == 2)
                        {
                            threshold = 90;
                        }
                        else if (room->roomType != 0)
                        {
                            threshold += 20;
                        }
                        shouldGenerate = roll < threshold;
                    }
                    if (!shouldGenerate && roll > 99 && userCount * 2 > monsterCount)
                    {
                        shouldGenerate = true;
                    }

                    if (shouldGenerate && generateFromRoom(roomNumber, mapNumber, *room, runtime))
                    {
                        ++generated;
                        if (generated > 8)
                        {
                            state.nextUser = user;
                            return;
                        }
                    }
                }
            }
            else if (room && room->roomType == 3)
            {
                fillTypeThreeRoom(roomNumber, mapNumber, *room, generated, runtime);
            }
        }

        state.nextUser = user;
        room = nullptr;

        std::int32_t cacheIndex = state.nextCachedRoom;
        for (; cacheIndex < runtime.terminalCount(); ++cacheIndex)
        {
            auto &source = state.rooms[static_cast<std::size_t>(cacheIndex)];
            if (source.roomNumber == 0)
            {
                continue;
            }

            for (std::int32_t exit = 0; exit < 10; ++exit)
            {
                if (!room || room->roomNumber != source.roomNumber || room->mapNumber != source.mapNumber)
                {
                    room = runtime.get_room_data(source.roomNumber, source.mapNumber);
                }
                if (!room)
                {
                    continue;
                }

                const auto destinationNumber = room->exitRooms[static_cast<std::size_t>(exit)];
                if (destinationNumber == 0 || runtime.genrdn(1, 100) >= 6)
                {
                    continue;
                }

                std::int32_t insertionIndex = 1000;
                // TODO: fix (native behavior): a match sets -1, but a later empty
                // entry replaces it, so most duplicate destinations are retained.
                for (std::int32_t scan = 0; scan < 0x200; ++scan)
                {
                    const auto cachedRoom = state.rooms[static_cast<std::size_t>(scan)].roomNumber;
                    if (cachedRoom == 0)
                    {
                        insertionIndex = scan;
                        break;
                    }
                    if (destinationNumber == cachedRoom)
                    {
                        insertionIndex = -1;
                    }
                }
                if (insertionIndex == -1)
                {
                    continue;
                }

                room = runtime.get_room_data(destinationNumber, lastPlayerMap);
                if (room && (room->roomType == 0 || room->roomType == 2))
                {
                    const auto destinationMonsters = countRoomMonsters(*room);
                    if (destinationMonsters < source.userCount)
                    {
                        exit = 10;
                        if (generateFromRoom(destinationNumber, lastPlayerMap, *room, runtime))
                        {
                            ++generated;
                            if (generated > 8)
                            {
                                state.nextCachedRoom = cacheIndex;
                                return;
                            }
                        }
                    }
                }
                else if (room && room->roomType == 3)
                {
                    fillTypeThreeRoom(destinationNumber, lastPlayerMap, *room, generated, runtime);
                }

                if (insertionIndex != 1000)
                {
                    auto &destination = state.rooms[static_cast<std::size_t>(insertionIndex)];
                    destination.roomNumber = destinationNumber;
                    destination.mapNumber = lastPlayerMap;
                }
            }
        }

        state.nextUser = 0;
        state.nextCachedRoom = 0;
    }

} // namespace wccmmud
