#include "profile_methods.hpp"

#include <cstdio>

namespace wccmmud
{
namespace
{

constexpr auto profileHeader = "\x1b[[\x1b[0;37;40m| \b \b \b \b]"
                               "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
constexpr auto brightRed = "\x1b[[\x1b[1;31m| \b \b \b \b]";

void append_text_value(ProfileRuntime &runtime, const char *label, std::string_view value)
{
    runtime.append(label);
    runtime.append(value);
    runtime.append("\r");
}

void append_number(ProfileRuntime &runtime, const char *label, std::int32_t value)
{
    char line[96]{};
    std::snprintf(line, sizeof line, "%s%d\r", label, value);
    runtime.append(line);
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

    runtime.append(profileHeader);

    // IDIV is not used here: SAR followed by ADC rounds a negative odd value
    // toward zero. C++ signed division has that same result.
    const auto adjustment = static_cast<std::int32_t>(player->publicValueAt706) / 2;
    const auto lifeMinutes = player->characterLifeAt7C0 + static_cast<std::uint32_t>(adjustment);
    char line[128]{};
    std::snprintf(line, sizeof line, "Life for this CHAR  %u minutes\r", static_cast<unsigned>(lifeMinutes));
    runtime.append(line);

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
    append_text_value(runtime, "Receive Items:      ", (player->flagsAt700 & 0x0008u) != 0 ? "Disabled" : "Enabled");
    append_text_value(runtime, "Warn on Evil:       ", (player->flagsAt700 & 0x0010u) != 0 ? "Yes" : "No");
    append_text_value(runtime, "Allow Telepaths:    ", (player->flagsAt700 & 0x0020u) != 0 ? "No" : "Yes");
    append_text_value(runtime, "Block Entrance Msg: ", (player->flagsAt7D4 & 0x0001u) != 0 ? "Yes" : "No");

    std::snprintf(line, sizeof line, "Allow Gossip:       %s (%u every 3 seconds)\r",
                  (player->flagsAt7D4 & 0x0002u) != 0 ? "No" : "Yes",
                  static_cast<unsigned>(player->messageLimit2At702));
    runtime.append(line);
    std::snprintf(line, sizeof line, "Allow Auction:      %s (%u every 3 seconds)\r",
                  (player->flagsAt7D4 & 0x0004u) != 0 ? "No" : "Yes",
                  static_cast<unsigned>(player->messageLimit4At703));
    runtime.append(line);

    if (player->gangNameAt6C8[0] != '\0')
    {
        append_text_value(runtime, "View gang members:  ", (player->flagsAt7D4 & 0x0008u) != 0 ? "Online" : "All");
    }

    runtime.append("Keep some exp:      ");
    runtime.append((player->flagsAt700 & 0x0400u) != 0 ? "Yes" : "No");
    if (!runtime.partialExperienceRetentionEnabled())
    {
        runtime.append("(Disabled on this system)");
    }
    runtime.append("\r");

    const auto messages = player->visibilityLevelAt722 == 0    ? "High"
                          : player->visibilityLevelAt722 == 10 ? "Medium"
                                                               : "Low";
    append_text_value(runtime, "Messages:           ", messages);

    std::snprintf(line, sizeof line, "Paging:             %s (%u every 3 seconds)\r",
                  player->pagingEnabledAt6E1 == 0 ? "Off" : "Ok", static_cast<unsigned>(player->maximumPagesAt6FE));
    runtime.append(line);
    append_text_value(runtime, "Talking Responses:  ", (player->flagsAt700 & 0x0100u) != 0 ? "Brief" : "Verbose");
    append_text_value(runtime, "Style:              ", (player->flagsAt700 & 0x0800u) != 0 ? "Technical" : "Fantasy");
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
            const auto debug = runtime.debugMode(user) == 0 ? "Off" : runtime.debugMode(user) == 2 ? "Partial" : "On";
            append_text_value(runtime, "Debug:              ", debug);
        }
    }

    runtime.tell_user(runtime.currentUser());
}

} // namespace wccmmud
