#include "profile_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        // 00484f9f: the 0;37;40 marker carries five "\b " pairs, like every other
        // 0;37;40 marker in the DLL.
        constexpr auto profileHeader = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]"
                                       "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]"; // 00484aaf

        // Each helper is one native prf call: the format's label and value arrive in
        // a single chunk.
        void append_text_value(ProfileRuntime &runtime, const char *label, std::string_view value)
        {
            std::string line(label);
            line += value;
            line += '\r';
            runtime.append(line);
        }

        void append_number(ProfileRuntime &runtime, const char *label, std::int32_t value)
        {
            append_text_value(runtime, label, std::to_string(value));
        }

        void append_rate(ProfileRuntime &runtime, const char *label, std::string_view value, std::int32_t rate)
        {
            append_text_value(runtime, label, std::string(value) + " (" + std::to_string(rate) + " every 3 seconds)");
        }

    } // namespace

    // 0043ae7c. The argument selects the profile being displayed, while the
    // finished shared buffer is sent to usrnum just as in the DLL.
    void display_profile(int user, ProfileRuntime &runtime)
    {
        const auto *player = runtime.get_player(user);
        if (!player)
        {
            return;
        }

        runtime.selectMessageBlock();
        runtime.append(profileHeader);

        // IDIV is not used here: SAR followed by ADC rounds a negative odd value
        // toward zero. C++ signed division has that same result. spr("%lu") then
        // prf("Life for this CHAR  %s minutes\r").
        const auto adjustment = static_cast<std::int32_t>(player->publicValueAt706) / 2;
        const auto lifeMinutes = player->characterLifeAt7C0 + static_cast<std::uint32_t>(adjustment);
        append_text_value(runtime, "Life for this CHAR  ", std::to_string(lifeMinutes) + " minutes");

        append_text_value(runtime, "Display Mode:       ", player->roomDescriptionModeAt5F0 == 0 ? "Brief" : "Verbose");

        std::string_view statusline;
        switch (player->statlineModeAt5F5)
        {
        case 0:
            statusline = "Off";
            break;
        case 1:
            statusline = "On";
            break;
        case 2:
            statusline = "Full";
            break;
        default:
            statusline = runtime.customStatusline(user);
            break;
        }
        append_text_value(runtime, "Statusline:         ", statusline);

        append_number(runtime, "Broadcast Channel:  ", static_cast<std::int16_t>(player->groupIdAt5F2));
        append_text_value(runtime, "Talking speed:      ", player->talkModeAt5F4 == 0 ? "Slow" : "Fast");
        append_text_value(runtime, "Follow Mode:        ", (player->flagsAt700 & 0x0001u) != 0 ? "Blind" : "Normal");
        append_text_value(runtime, "Attack Interrupts:  ", (player->flagsAt700 & 0x0002u) != 0 ? "On" : "Off");
        append_text_value(runtime,
                          "Receive Items:      ", (player->flagsAt700 & 0x0008u) != 0 ? "Disabled" : "Enabled");
        append_text_value(runtime, "Warn on Evil:       ", (player->flagsAt700 & 0x0010u) != 0 ? "Yes" : "No");
        append_text_value(runtime, "Allow Telepaths:    ", (player->flagsAt700 & 0x0020u) != 0 ? "No" : "Yes");
        append_text_value(runtime, "Block Entrance Msg: ", (player->flagsAt7D4 & 0x0001u) != 0 ? "Yes" : "No");
        append_rate(runtime, "Allow Gossip:       ", (player->flagsAt7D4 & 0x0002u) != 0 ? "No" : "Yes",
                    player->messageLimit2At702);
        append_rate(runtime, "Allow Auction:      ", (player->flagsAt7D4 & 0x0004u) != 0 ? "No" : "Yes",
                    player->messageLimit4At703);

        if (player->gangNameAt6C8[0] != '\0')
        {
            append_text_value(runtime, "View gang members:  ", (player->flagsAt7D4 & 0x0008u) != 0 ? "Online" : "All");
        }

        runtime.append(std::string("Keep some exp:      ") + ((player->flagsAt700 & 0x0400u) != 0 ? "Yes" : "No"));
        if (!runtime.partialExperienceRetentionEnabled())
        {
            runtime.append("(Disabled on this system)");
        }
        runtime.append("\r");

        const auto messages = player->visibilityLevelAt722 == 0    ? "High"
                              : player->visibilityLevelAt722 == 10 ? "Medium"
                                                                   : "Low";
        append_text_value(runtime, "Messages:           ", messages);

        append_rate(runtime, "Paging:             ", player->pagingEnabledAt6E1 == 0 ? "Off" : "Ok",
                    player->maximumPagesAt6FE);
        append_text_value(runtime, "Talking Responses:  ", (player->flagsAt700 & 0x0100u) != 0 ? "Brief" : "Verbose");
        append_text_value(runtime,
                          "Style:              ", (player->flagsAt700 & 0x0800u) != 0 ? "Technical" : "Fantasy");
        append_number(runtime, "Colour Palette:     ", player->colourModeAt7D0);

        if (player->suicidePasswordAt6E4[0] == '\0')
        {
            runtime.append(brightRed);
            runtime.append("You do not have a suicide password set.\r");
        }
        if (runtime.sysopAccessEnabled(user))
        {
            runtime.append(brightRed);
            runtime.append("SYSOP ACCESS ENABLED\r");
            if (runtime.debugDisplayAvailable())
            {
                const auto debug = runtime.debugMode(user) == 0   ? "Off"
                                   : runtime.debugMode(user) == 2 ? "Partial"
                                                                  : "On";
                append_text_value(runtime, "Debug:              ", debug);
            }
        }

        runtime.tell_user(runtime.currentUser());
        runtime.resetMessageBlock();
    }

} // namespace wccmmud
