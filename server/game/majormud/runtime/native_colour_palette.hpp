#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace wccmmud::runtime
{

    // wccmmud.dll 0048f080..0048f16f: 15 message categories, four player palettes.
    // tell_game/tell_room index it as category * 16 + palette * 4. These are the
    // original prf wrappers; the TCP host translates them when it sends output.
    inline std::string_view nativeColourSequence(std::uint8_t category, std::uint8_t palette)
    {
        constexpr std::string_view green = "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr std::string_view yellow = "\x1b[[\x1b[0;33m| \b \b \b \b]";
        constexpr std::string_view magenta = "\x1b[[\x1b[0;35m| \b \b \b \b]";
        constexpr std::string_view brightMagenta = "\x1b[[\x1b[1;35m| \b \b \b \b]";
        constexpr std::string_view white = "\x1b[[\x1b[0;37m| \b \b \b \b]";
        constexpr std::string_view cyan = "\x1b[[\x1b[0;36m| \b \b \b \b]";
        constexpr std::string_view brightCyan = "\x1b[[\x1b[1;36m| \b \b \b \b]";
        constexpr std::string_view brightWhite = "\x1b[[\x1b[1;37m| \b \b \b \b]";
        constexpr std::string_view brightRed = "\x1b[[\x1b[1;31m| \b \b \b \b]";
        constexpr std::string_view darkRed = "\x1b[[\x1b[0;31m| \b \b \b \b]";
        constexpr std::string_view brightBlue = "\x1b[[\x1b[1;34m| \b \b \b \b]";
        constexpr std::string_view blackOnWhite = "\x1b[[\x1b[0;30m| \b \b \b \b]\x1b[[\x1b[47m| \b \b \b]";
        constexpr std::string_view blackBackground = "\x1b[[\x1b[40m| \b \b \b]";

        static constexpr std::array<std::array<std::string_view, 4>, 15> colours{{
            {{green, yellow, green, green}},                    // 0048f080
            {{magenta, green, brightMagenta, magenta}},         // 0048f090
            {{white, white, cyan, cyan}},                       // 0048f0a0
            {{"", "", brightCyan, brightCyan}},                 // 0048f0b0
            {{brightWhite, brightWhite, white, white}},         // 0048f0c0
            {{brightRed, brightRed, brightRed, brightRed}},     // 0048f0d0
            {{brightBlue, brightBlue, brightCyan, brightCyan}}, // 0048f0e0
            {{brightRed, brightRed, brightRed, brightRed}},     // 0048f0f0
            {{brightMagenta, "", "", brightMagenta}},           // 0048f100
            {{brightRed, darkRed, blackOnWhite, brightRed}},    // 0048f110
            {{"", "", blackBackground, ""}},                    // 0048f120
            {{green, green, "", green}},                        // 0048f130
            {{green, green, green, green}},                     // 0048f140
            {{white, white, white, brightCyan}},                // 0048f150
            {{magenta, cyan, brightMagenta, brightCyan}},       // 0048f160
        }};
        return colours[category][palette];
    }

} // namespace wccmmud::runtime
