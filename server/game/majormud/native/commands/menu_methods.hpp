#pragma once

#include "addon_methods.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    class MainMenuRuntime : public BufferedGameOutput
    {
        public:
            virtual void selectGameMessageBlock() = 0;
            virtual void resetMessageBlock() = 0;
            virtual void appendMessage(std::int32_t number, std::string_view substitution = {}) = 0;
            // uacoff(user) supplies the account record, whose first field is its ID.
            virtual std::string_view userAccount(int user) const = 0;
            virtual bool canUserChangeRace(std::string_view account, std::int32_t &gameMinutesLeft) = 0;
            virtual bool raceAndClassChangeEnabled() const = 0;
            virtual bool userIsSysop(int user) const = 0;
            virtual std::uint8_t tournamentMode() const = 0;
    };

    void prf_menu(int user, MudAddonRegistry &addons, MainMenuRuntime &runtime);

} // namespace wccmmud
