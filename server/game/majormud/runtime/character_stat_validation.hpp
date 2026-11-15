#pragma once

#include "game_records.hpp"
#include <array>
#include <string>

namespace wccmmud::runtime
{

    // Supplies the native ljnvfy callback with the current host form and the
    // committed lower bounds. Arrays use DAT order (INT, WILL, STR, HEALTH, AGIL, CHA).
    // The caller owns numeric input filtering, field navigation and full repaint.
    bool validateStatEditorField(const RaceRecord &race, const std::array<std::int16_t, 6> &minimum,
                                 const std::array<std::int16_t, 6> &draft, std::uint16_t budget, int nativeField,
                                 std::string &text, std::string &error, bool blankLastNameAllowed = false);

} // namespace wccmmud::runtime
