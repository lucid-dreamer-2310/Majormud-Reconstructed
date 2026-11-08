#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace wccmmud::runtime
{

// Terminal presentation of the expanded character form. Fields follow the
// original FSD order; the three stat arrays retain RaceRecord/DAT order.
struct CharacterStatScreenView
{
        std::string_view givenName;
        std::string_view familyName;
        std::string_view raceName;
        std::string_view className;
        const std::array<std::int16_t, 6> &minimumStats;
        const std::array<std::int16_t, 6> &maximumStats;
        const std::array<std::int16_t, 6> &currentStats;
        std::string_view hairLength;
        std::string_view hairColor;
        std::string_view eyeColor;
        std::uint16_t characterPointsRemaining;
        int selectedField = 0;
        std::string_view exitChoice = "SAVE";
};

// ANSI colors plus single-byte CP437 line art for BBS clients such as MegaMud.
std::string renderCharacterStatScreen(const CharacterStatScreenView &view);

} // namespace wccmmud::runtime
