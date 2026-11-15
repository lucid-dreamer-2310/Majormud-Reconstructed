#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    struct VacationState
    {
            bool configured = false;     // DLL byte_4790d4
            std::uintptr_t database = 0; // DLL dword_479150
            bool active = false;         // DLL byte_48ef10
    };

    class VacationRuntime : public BufferedGameOutput
    {
        public:
            virtual void log(std::string_view message) = 0;
            virtual void prfMenu(int user) = 0;
            virtual void setUserSubstate(int user, std::int32_t substate) = 0;
            virtual int upperCase(unsigned char value);
            virtual void putVacation();
            virtual void restoreVacation();
    };

    void initialize_vacation_module(VacationState &state, VacationRuntime &runtime);
    void display_vacation_list_header(BufferedGameOutput &output);
    void append_vacation_menu(const VacationState &state, BufferedGameOutput &output);
    void handle_vacation_menu(int argumentCount, std::string_view command, VacationState &state,
                              VacationRuntime &runtime);

    bool any_active_users_in_arena(GameSessions &sessions, PlayerRecords &players, RoomRecords &rooms);

} // namespace wccmmud
