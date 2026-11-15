#include "autoplay_methods.hpp"

#include <algorithm>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr const char *kDirections[10] = {"N", "S", "E", "W", "NE", "NW", "SE", "SW", "U", "D"};

    } // namespace

    // 00420f9e. The original uses the same global input pointer for each user,
    // so an ATTACK choice with no visible monster leaves the previous line intact.
    void tick_autoplay(EmulationState &emulation, DiagnosticDisplayState &display, PlayerRecords &players,
                       RoomRecords &rooms, MonsterRecords &monsters, GameSessions &sessions,
                       const AutocombatState &combat, RandomSource &random, AutoplayRuntime &runtime)
    {
        update_diagnostic_display(3, display, runtime);
        const int terminalCount = std::min(runtime.terminalCount(), static_cast<int>(emulation.users.size()));
        for (int user = 0; user < terminalCount; ++user)
        {
            if (emulation.users[static_cast<std::size_t>(user)] == 0)
            {
                continue;
            }
            if (!is_active_game_user(user, sessions))
            {
                emulation.users[static_cast<std::size_t>(user)] = 0;
                continue;
            }

            const int branch = random.genrdn(0, 11);
            if (branch < 6)
            {
                const auto map = get_player_map(user, players);
                const auto number = get_player_room(user, players);
                const auto *room = rooms.get_room_data(number, map);
                runtime.setHostInput("EXITS");
                if (room)
                {
                    for (int direction = 0; direction < 10; ++direction)
                    {
                        if (room->exitRooms[direction] != 0 && random.genrdn(0, 100) < direction * 5 + 50)
                        {
                            runtime.setHostInput(kDirections[direction]);
                            break;
                        }
                    }
                }
            }
            else
            {
                switch (random.genrdn(0, 8))
                {
                case 0:
                    runtime.setHostInput("STATUS");
                    break;
                case 1:
                    runtime.setHostInput(std::string(1, runtime.sayPrefix()) + "Hi there, how are you?");
                    break;
                case 2:
                    runtime.setHostInput(std::string(1, runtime.yellPrefix()) + "Help me!  I'm lost!");
                    break;
                case 3:
                    runtime.setHostInput("INVENTORY");
                    break;
                case 4:
                    runtime.setHostInput("TOPTEN");
                    break;
                case 5:
                    runtime.setHostInput("HIDE");
                    break;
                case 6:
                    runtime.setHostInput("PARTY");
                    break;
                case 7:
                    if (is_inside_autocombat(user, combat))
                    {
                        runtime.setHostInput("BREAK");
                    }
                    else
                    {
                        const auto map = get_player_map(user, players);
                        const auto number = get_player_room(user, players);
                        const auto *room = rooms.get_room_data(number, map);
                        if (!room)
                        {
                            throw AutoplayRoomFault();
                        }
                        for (const auto id : room->monsterIds)
                        {
                            if (id == 0)
                            {
                                continue;
                            }
                            const auto *monster = monsters.get_monster_data(id);
                            if (monster)
                            {
                                runtime.setHostInput("ATTACK " + std::string(monster->name));
                                break;
                            }
                        }
                    }
                    break;
                default:
                    runtime.setHostInput("LOOK");
                    break;
                }
            }
            runtime.append("->AutoPlay<- :" + std::string(runtime.hostInput()) + "\r");
            runtime.tell_user(user);
            runtime.parseHostInput();
            runtime.selectCurrentUser(user);
            runtime.handleHostInput();
        }
        update_diagnostic_display(11, display, runtime);
    }

} // namespace wccmmud
