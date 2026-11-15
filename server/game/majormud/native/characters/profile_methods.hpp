#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    class ProfileRuntime : public PlayerRecords, public BufferedGameOutput
    {
        public:
            // Runtime entry +0x58 supplies the text for status-line modes other than
            // the three built-in values.
            virtual std::string_view customStatusline(int user) const = 0;

            // The native twenty-byte per-user runtime entry stores debug mode at +0
            // and the sysop-access flag at +1.
            virtual std::uint8_t debugMode(int user) const = 0;
            virtual bool sysopAccessEnabled(int user) const = 0;

            // DAT_004790d4 and DAT_00482d98 respectively.
            virtual bool debugDisplayAvailable() const = 0;
            virtual bool partialExperienceRetentionEnabled() const = 0;

            // setmbk(DAT_00479108) before the first line and rstmbk after tell_user.
            virtual void selectMessageBlock() = 0;
            virtual void resetMessageBlock() = 0;
    };

    // 0043ae7c. Render the saved display, communication, paging, and access
    // preferences for a player's profile.
    void display_profile(int user, ProfileRuntime &runtime);

} // namespace wccmmud
