#pragma once

#include <cstdint>

namespace wccmmud
{

    // 0040dd44. Writes the command number (10 on failure) and returns 0 or 1.
    // The input is one command word; whitespace is not stripped. The four chat
    // punctuation forms accept arbitrary tails. This uses the same C-locale
    // character folding as the existing letter-family parser reconstructions.
    //
    // Preserve the native buffer contract: command must be non-null, readable,
    // NUL-terminated, and separate from commandNumber. For a BORROW suffix with a
    // nonzero byte 6, byte 8 must also be readable even if byte 7 is NUL. That
    // original overread is retained and documented as REC-005 in ISSUES.md.
    std::uint32_t parse_command(std::int32_t &commandNumber, const char *command);

} // namespace wccmmud
