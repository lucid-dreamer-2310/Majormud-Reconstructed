#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string_view>

namespace wccmmud::runtime
{

    // Stock wccuser2.dat key 1 is a case-sensitive ZSTRING at +0x1e. The Btrieve
    // comparison stops at the first NUL and orders remaining bytes unsigned.
    inline std::string_view playerNameKey(const char *value, std::size_t bytes)
    {
        const auto *end = static_cast<const char *>(std::memchr(value, '\0', bytes));
        return {value, end ? static_cast<std::size_t>(end - value) : bytes};
    }

    inline bool playerNameKeyLess(std::string_view a, std::string_view b)
    {
        return std::lexicographical_compare(
            a.begin(), a.end(), b.begin(), b.end(),
            [](char left, char right) { return static_cast<unsigned char>(left) < static_cast<unsigned char>(right); });
    }

} // namespace wccmmud::runtime
