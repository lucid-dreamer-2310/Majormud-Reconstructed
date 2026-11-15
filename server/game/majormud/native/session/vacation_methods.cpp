#include "vacation_methods.hpp"

#include <cctype>
#include <cstdio>

namespace wccmmud
{
    namespace
    {
        constexpr auto clearWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";

    }

    // 0046b812.
    void initialize_vacation_module(VacationState &state, VacationRuntime &runtime)
    {
        if (!state.configured)
        {
            state.active = false;
            return;
        }
        if (state.database != 0)
        {
            state.active = true;
            return;
        }
        state.active = false;
        runtime.log("No vacation database found so vacation module inactive\r\n");
    }

    // 0046b7d4. The native method emits only the heading; the two mutation menu
    // callbacks in this DLL version are empty stubs.
    void display_vacation_list_header(BufferedGameOutput &output)
    {
        output.append("Characters currently on vacation:\r");
        // The DLL makes one formatted prf call for all five columns.
        char columns[128];
        std::snprintf(columns, sizeof columns, "%-30.30s %-10.10s %-10.10s %-10.10s %-10.10s\r", "Name", "Race",
                      "Class", "Experience", "Level");
        output.append(columns);
        output.tell_user(output.currentUser());
    }

    // 0046b847. This appends to the shared output buffer and deliberately does not
    // send it; the caller controls flushing.
    void append_vacation_menu(const VacationState &state, BufferedGameOutput &output)
    {
        if (!state.active)
        {
            output.append("N/A\r");
            return;
        }
        output.append("MajorMUD Vacations\r\r");
        output.append("P - Put character on vacation\r");
        output.append("L - List vacationing characters\r");
        output.append("R - Restore a vacationing character\r");
        output.append("X - Exit (return to main MajorMUD Menu)\r");
    }

    int VacationRuntime::upperCase(unsigned char value)
    {
        return std::toupper(value);
    }

    void VacationRuntime::putVacation()
    {
    }

    void VacationRuntime::restoreVacation()
    {
    }

    // 0046b894. Native margc gates whether margv[0] is read at all.
    void handle_vacation_menu(int argumentCount, std::string_view command, VacationState &state,
                              VacationRuntime &runtime)
    {
        const int user = runtime.currentUser();
        if (argumentCount == 0)
        {
            append_vacation_menu(state, runtime);
            runtime.tell_user(user);
            return;
        }
        const auto choice = runtime.upperCase(command.empty() ? 0 : static_cast<unsigned char>(command.front()));
        switch (choice)
        {
        case 'L':
            display_vacation_list_header(runtime);
            return;
        case 'P':
            runtime.putVacation();
            return;
        case 'R':
            runtime.restoreVacation();
            return;
        case 'X':
            runtime.prfMenu(user);
            runtime.append(clearWhite);
            runtime.tell_user(user);
            runtime.setUserSubstate(user, 0x38);
            return;
        default:
            append_vacation_menu(state, runtime);
            runtime.tell_user(user);
            return;
        }
    }

    // 004626a9. Room type 5 is the arena; SYSOP recovery toggles refuse to change
    // while any active game user is inside one.
    bool any_active_users_in_arena(GameSessions &sessions, PlayerRecords &players, RoomRecords &rooms)
    {
        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, sessions))
            {
                continue;
            }
            const auto *player = players.get_player(user);
            if (!player)
            {
                continue;
            }
            const auto *room = rooms.get_room_data(player->roomNumber, player->mapNumber);
            if (room && room->roomType == 5)
            {
                return true;
            }
        }
        return false;
    }

} // namespace wccmmud
