#pragma once

#include <cstdint>
#include <cstring>
#include <string>

namespace wccmmud::runtime
{

    // Loaded original WGS imports _atol from CW3220MT.DLL. Its decimal
    // accumulation wraps at 32 bits rather than clamping on overflow as the
    // MinGW strtol used by this host does. Keep the signed result's bit pattern.
    inline std::int32_t borlandAtol32(const char *text) noexcept
    {
        const auto *cursor = reinterpret_cast<const unsigned char *>(text);
        while (*cursor == ' ' || (*cursor >= 9 && *cursor <= 13))
        {
            ++cursor;
        }
        const bool negative = *cursor == '-';
        if (negative || *cursor == '+')
        {
            ++cursor;
        }
        std::uint32_t bits = 0;
        while (*cursor >= '0' && *cursor <= '9')
        {
            bits = bits * 10u + static_cast<std::uint32_t>(*cursor - '0');
            ++cursor;
        }
        if (negative)
        {
            bits = 0u - bits;
        }
        std::int32_t result;
        std::memcpy(&result, &bits, sizeof result);
        return result;
    }

    // WG strpln/depad and the original CW3220MT default classification table.
    // Only trailing HT/LF/VT/FF/CR, space and Ctrl-Z are removed. In particular,
    // high bytes, backspaces and interior/leading whitespace remain unchanged.
    inline std::size_t depaddedLength(const char *text) noexcept
    {
        auto length = std::strlen(text);
        while (length != 0)
        {
            const auto value = static_cast<unsigned char>(text[length - 1]);
            if (value != ' ' && value != 0x1a && !(value >= 9 && value <= 13))
            {
                break;
            }
            --length;
        }
        return length;
    }

    inline void depadText(char *text) noexcept
    {
        // The original writes one terminator; bytes following it are preserved.
        text[depaddedLength(text)] = '\0';
    }

    inline void depadText(std::string &text)
    {
        // Owned host text represents the visible C string, including its first-NUL
        // boundary. Packed record callers use the char* overload to retain tails.
        text.resize(depaddedLength(text.c_str()));
    }

    // Callers supply valid NUL-terminated buffers. Size_t indexing is retained at
    // this host boundary; original depad's signed-short index for stripped lengths
    // above 32767, and runtime changes to the CRT table, are not emulated here.

} // namespace wccmmud::runtime
