#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace wccmmud::runtime
{

    inline std::string formatInventorySearchDiagnostic(std::string_view line)
    {
        std::string result(line);
        result.push_back('\r');
        return result;
    }

    inline std::string formatFindResultDiagnostic(int matches, std::uint32_t type, std::uint32_t result)
    {
        // Original PRF uses %d for all three DWORD arguments. Preserve the
        // signed 32-bit rendering without relying on out-of-range casts.
        const auto signedWord = [](std::uint32_t word) -> std::int64_t {
            return word < 0x80000000u ? static_cast<std::int64_t>(word)
                                      : static_cast<std::int64_t>(word) - 0x100000000LL;
        };
        return "find result: " + std::to_string(matches) + "/" + std::to_string(signedWord(type)) + "/" +
               std::to_string(signedWord(result)) + "\r";
    }

} // namespace wccmmud::runtime
