#pragma once

#include "native_scalar.hpp"

#include "command_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    struct UserPollingEntry
    {
            NativeScalar<std::uint32_t> flags = 0; // native entry +0, stride 0xc0
            NativeScalar<std::int32_t> stage = 0;  // +4
            NativeScalar<std::int32_t> target = 0; // +8
    };

    struct UserPollingState
    {
            std::int32_t savePeriodBase = 1;       // DAT_00479640
            std::int32_t savePeriodMultiplier = 1; // DAT_00482d80
            std::int32_t tick = 0;                 // DAT_00479650
    };

    class UserPollingRuntime : public BufferedGameOutput
    {
        public:
            virtual UserPollingEntry &pollingEntry(int user) = 0;
            virtual void serviceHost(std::int32_t mode) = 0; // FUN_0040af71
            virtual void handleCharInput(int user) = 0;
            virtual void slowUpdateNextMonster() = 0;
            virtual void fastUpdateNextMonster() = 0;
            virtual void mediumUpdateNextMonster() = 0;
            virtual void saveNextBuffer() = 0;
            virtual void servicePeriod(std::int32_t period) = 0; // FUN_004029d7
            virtual void displayNextTopTen() = 0;
            virtual void displayNextGangMember() = 0; // FUN_0043c2a2
            virtual void displayNextTopTenGang() = 0;
            virtual void displayNextReportedUser() = 0;
            virtual void displayUsersBankbooks(int target) = 0;
            virtual void displayUsersSpells(int target, std::int32_t command) = 0;
            virtual void displayProfile(int target) = 0;
            virtual void displayPlayerAbilities(int user) = 0; // FUN_0043cf83
            virtual void prfPrompt(int user) = 0;
            virtual void completeHostInput(int user, int first, int second) = 0;
    };

    void ljngame_user_polling_routine(UserPollingState &state, UserPollingRuntime &runtime);

} // namespace wccmmud
