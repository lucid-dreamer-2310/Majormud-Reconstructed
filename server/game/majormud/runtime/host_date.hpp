#pragma once
#include <cstdint>
#include <ctime>
#include <cstdio>
#include <string>

namespace wccmmud::runtime
{
    // Supplied DNTAPI.H dddate/dttime. DOS time stores seconds in two-second units.
    inline std::uint16_t packHostDate(const std::tm &value)
    {
        return static_cast<std::uint16_t>((static_cast<std::uint32_t>(value.tm_year - 80) << 9) +
                                          ((value.tm_mon + 1) << 5) + value.tm_mday);
    }

    inline std::uint16_t packHostTime(const std::tm &value)
    {
        return static_cast<std::uint16_t>((value.tm_hour << 11) + (value.tm_min << 5) + (value.tm_sec >> 1));
    }

    // WG DNTAPI.C nctime / prnTime(PRNT_HMS + PRNT_PAD). Invalid packed
    // hour/minute/second fields produce an empty string, not normalized time.
    inline std::string formatHostTime(std::uint16_t time)
    {
        const unsigned hour = (time >> 11) & 31u;
        const unsigned minute = (time >> 5) & 63u;
        const unsigned second = (time & 31u) * 2u;
        if (hour > 23 || minute > 59 || second > 59)
        {
            return {};
        }
        char output[9]{};
        std::snprintf(output, sizeof output, "%02u:%02u:%02u", hour, minute, second);
        return output;
    }

    // WG DNTAPI.C ncedat / prnDate(PRND_DMMCY): packed DOS date, uppercase
    // DD-MMM-YY, and an empty string for invalid calendar dates. The supplied
    // host's English month table is used; its mutable table is not exposed here.
    inline std::string formatEuropeanHostDate(std::uint16_t date)
    {
        const unsigned year = 1980u + ((date >> 9) & 0x7fu);
        const unsigned month = (date >> 5) & 0x0fu;
        const unsigned day = date & 0x1fu;
        if (month < 1 || month > 12 || day < 1)
        {
            return {};
        }
        constexpr unsigned monthDays[]{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        unsigned maximum = monthDays[month - 1];
        if (month == 2 && (year & 3u) == 0 && (year % 100u != 0 || year % 400u == 0))
        {
            ++maximum;
        }
        if (day > maximum)
        {
            return {};
        }
        constexpr const char *months[]{"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                       "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
        char output[10]{};
        std::snprintf(output, sizeof output, "%02u-%s-%02u", day, months[month - 1], year % 100u);
        return output;
    }
} // namespace wccmmud::runtime
