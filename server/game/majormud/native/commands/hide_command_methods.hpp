#pragma once

#include "drop_command_methods.hpp"
#include "utility_methods.hpp"

namespace wccmmud
{

    class HideCommandRuntime : public DropCommandRuntime,
                               public GameSessions,
                               public UserAbilities,
                               public RandomSource,
                               public UserOutput
    {
        public:
            void tell(int user, std::string_view message) override
            {
                append(message);
                tell_user(user);
            }

            virtual bool monsterCouldAttack(int user, PlayerRecord *player) = 0;
            virtual void addDelay(int user, std::uint8_t amount) = 0;
    };

    std::uint32_t cmd_hide(PlayerRecord *player, AutocombatState &combat, HideCommandRuntime &runtime);

} // namespace wccmmud
