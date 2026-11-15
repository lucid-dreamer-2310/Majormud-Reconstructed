#include "activation_methods.hpp"

#include "misc_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        bool tailMatches(const char *value, std::size_t offset, const char *expected)
        {
            while (*expected != '\0')
            {
                if (value[offset] != *expected)
                {
                    return false;
                }
                ++offset;
                ++expected;
            }
            return true;
        }

    } // namespace

    // 0040b061. The first successful lookup preserves the stored start date;
    // absent records are inserted with today's packed host date.
    bool demo_period_active(DemoPeriodRuntime &runtime)
    {
        constexpr std::string_view requiredUserId = "WCCREQUIREDUSERID";
        constexpr std::string_view applicationId = "WCCMMUDD";
        std::uint16_t startDate = 0;
        std::int32_t daysLeft = 0;
        if (runtime.acquireDemoStartDate(requiredUserId, applicationId, startDate))
        {
            const auto start = runtime.convertPackedDate(startDate);
            const auto today = runtime.convertPackedDate(runtime.currentPackedDate());
            daysLeft = 14 - (static_cast<std::int32_t>(today) - static_cast<std::int32_t>(start));
            if (daysLeft <= 0)
            {
                daysLeft = 0;
            }
        }
        else
        {
            startDate = runtime.currentPackedDate();
            runtime.insertDemoStartDate(requiredUserId, applicationId, startDate);
            daysLeft = 14;
        }
        runtime.resetDemoDatabaseBlock();

        if (daysLeft != 0)
        {
            runtime.showDemoNotice("MajorMUD - Notice", std::to_string(daysLeft) + " Demo days left");
        }
        else
        {
            runtime.showDemoNotice("MajorMUD - Notice", "Demo Expired");
        }
        return daysLeft != 0;
    }

    // 0040d7ca. The caller enters here for a leading zero, but the helper repeats
    // that test. Explicit false branches are retained even when they share the
    // final result so the embedded allow/deny tree remains reviewable.
    bool zero_prefixed_turn_number_is_preauthorized(const char *turnNumber)
    {
        if (turnNumber[0] != '0')
        {
            return false;
        }
        switch (turnNumber[1])
        {
        case '2':
            if (turnNumber[2] == '3')
            {
                if (tailMatches(turnNumber, 3, "41716"))
                {
                    return true;
                }
            }
            else if (turnNumber[2] == '7' && tailMatches(turnNumber, 3, "61153"))
            {
                return true;
            }
            break;
        case '3':
            if (tailMatches(turnNumber, 2, "308549"))
            {
                return true;
            }
            break;
        case '4':
            if (tailMatches(turnNumber, 2, "456449"))
            {
                return true;
            }
            break;
        case '5':
            if (tailMatches(turnNumber, 2, "952961"))
            {
                return true;
            }
            break;
        case '6':
            if (tailMatches(turnNumber, 2, "065025"))
            {
                return true;
            }
            break;
        case '7':
            break;
        case '8':
            if (turnNumber[2] == '4')
            {
                if (tailMatches(turnNumber, 3, "55745"))
                {
                    return false;
                }
            }
            else if (turnNumber[2] == '5' && tailMatches(turnNumber, 3, "95521"))
            {
                return true;
            }
            break;
        case '9':
            if (tailMatches(turnNumber, 2, "743425"))
            {
                return true;
            }
            break;
        }
        return false;
    }

    // 0040b193. Every comparison follows the original outer and second-digit
    // branch tree. Some embedded numbers intentionally return false. Case 50 also
    // falls through to case 54 in the DLL and therefore accepts two extra suffixes.
    bool turn_number_is_preauthorized(const char *turnNumber)
    {
        switch (turnNumber[0])
        {
        case '0':
            return zero_prefixed_turn_number_is_preauthorized(turnNumber);
        case '1':
            switch (turnNumber[1])
            {
            case '1':
                if (tailMatches(turnNumber, 2, "954817"))
                {
                    return true;
                }
                break;
            case '3':
                if (tailMatches(turnNumber, 2, "831233"))
                {
                    return true;
                }
                break;
            case '4':
                if (turnNumber[2] == '4')
                {
                    if (tailMatches(turnNumber, 3, "66561"))
                    {
                        return true;
                    }
                }
                else if (turnNumber[2] == '5' && tailMatches(turnNumber, 3, "71521"))
                {
                    return true;
                }
                break;
            case '5':
                if (turnNumber[2] == '4')
                {
                    if (tailMatches(turnNumber, 3, "32129"))
                    {
                        return true;
                    }
                }
                else if (turnNumber[2] == '8' && tailMatches(turnNumber, 3, "86914"))
                {
                    return true;
                }
                break;
            case '6':
                if (tailMatches(turnNumber, 2, "876621"))
                {
                    return true;
                }
                break;
            case '7':
                if (tailMatches(turnNumber, 2, "964417"))
                {
                    return true;
                }
                break;
            case '8':
                if (tailMatches(turnNumber, 2, "377921"))
                {
                    return true;
                }
                break;
            case '9':
                if (turnNumber[2] == '6')
                {
                    if (turnNumber[3] == '3')
                    {
                        if (tailMatches(turnNumber, 4, "6161"))
                        {
                            return true;
                        }
                    }
                    else if (turnNumber[3] == '5' && tailMatches(turnNumber, 4, "3825"))
                    {
                        return true;
                    }
                }
                break;
            }
            break;
        case '2':
            switch (turnNumber[1])
            {
            case '0':
                if (tailMatches(turnNumber, 2, "514433"))
                {
                    return true;
                }
                break;
            case '4':
                if (tailMatches(turnNumber, 2, "143361"))
                {
                    return true;
                }
                break;
            case '5':
                if (tailMatches(turnNumber, 2, "539521"))
                {
                    return true;
                }
                break;
            case '6':
                if (tailMatches(turnNumber, 2, "797761"))
                {
                    return false;
                }
                break;
            case '7':
                if (tailMatches(turnNumber, 2, "047809"))
                {
                    return true;
                }
                break;
            case '8':
                if (turnNumber[2] == '6')
                {
                    if (tailMatches(turnNumber, 3, "26945"))
                    {
                        return true;
                    }
                }
                else if (turnNumber[2] == '7' && tailMatches(turnNumber, 3, "13601"))
                {
                    return true;
                }
                break;
            case '9':
                if (tailMatches(turnNumber, 2, "873349"))
                {
                    return true;
                }
                break;
            }
            break;
        case '3':
            switch (turnNumber[1])
            {
            case '1':
                if (tailMatches(turnNumber, 2, "759745"))
                {
                    return true;
                }
                break;
            case '5':
                if (turnNumber[2] == '4')
                {
                    if (tailMatches(turnNumber, 3, "16321"))
                    {
                        return false;
                    }
                }
                else if (turnNumber[2] == '7' && tailMatches(turnNumber, 3, "47201"))
                {
                    return false;
                }
                break;
            case '6':
                if (tailMatches(turnNumber, 2, "412609"))
                {
                    return true;
                }
                break;
            case '7':
                if (tailMatches(turnNumber, 2, "773441"))
                {
                    return true;
                }
                break;
            case '9':
                if (tailMatches(turnNumber, 2, "665729"))
                {
                    return true;
                }
                break;
            }
            break;
        case '4':
            if (turnNumber[1] == '1')
            {
                if (tailMatches(turnNumber, 2, "750913"))
                {
                    return true;
                }
            }
            else if (turnNumber[1] == '2')
            {
                if (tailMatches(turnNumber, 2, "209857"))
                {
                    return true;
                }
            }
            else if (turnNumber[1] == '7')
            {
                if (turnNumber[2] == '3')
                {
                    if (turnNumber[3] == '2')
                    {
                        if (tailMatches(turnNumber, 4, "3457"))
                        {
                            return true;
                        }
                    }
                    else if (tailMatches(turnNumber, 3, "41121"))
                    {
                        return true;
                    }
                }
            }
            else if (turnNumber[1] == '9')
            {
                if (turnNumber[2] == '0')
                {
                    if (tailMatches(turnNumber, 3, "05121"))
                    {
                        return true;
                    }
                }
                else if (turnNumber[2] == '6' && tailMatches(turnNumber, 3, "11521"))
                {
                    return true;
                }
            }
            break;
        case '5':
            switch (turnNumber[1])
            {
            case '0':
                if (tailMatches(turnNumber, 2, "132153"))
                {
                    return true;
                }
                [[fallthrough]];
            case '4':
                if (turnNumber[2] == '0')
                {
                    if (tailMatches(turnNumber, 3, "59713"))
                    {
                        return true;
                    }
                }
                else if (turnNumber[2] == '4' && tailMatches(turnNumber, 3, "73217"))
                {
                    return true;
                }
                break;
            case '5':
                if (tailMatches(turnNumber, 2, "701953"))
                {
                    return false;
                }
                break;
            case '7':
                if (turnNumber[2] == '2')
                {
                    if (tailMatches(turnNumber, 3, "16129"))
                    {
                        return false;
                    }
                }
                else if (turnNumber[2] == '6' && tailMatches(turnNumber, 3, "00129"))
                {
                    return false;
                }
                break;
            case '8':
                if (tailMatches(turnNumber, 2, "968513"))
                {
                    return true;
                }
                break;
            case '9':
                if (tailMatches(turnNumber, 2, "777921"))
                {
                    return true;
                }
                break;
            }
            break;
        case '6':
            switch (turnNumber[1])
            {
            case '4':
                if (turnNumber[2] == '2')
                {
                    if (tailMatches(turnNumber, 3, "32001"))
                    {
                        return true;
                    }
                }
                else if (turnNumber[2] == '9' && tailMatches(turnNumber, 3, "38753"))
                {
                    return true;
                }
                break;
            case '5':
                if (turnNumber[2] == '4')
                {
                    if (turnNumber[3] == '1')
                    {
                        if (tailMatches(turnNumber, 4, "9457"))
                        {
                            return true;
                        }
                    }
                    else if (turnNumber[3] == '9' && tailMatches(turnNumber, 4, "3521"))
                    {
                        return true;
                    }
                }
                break;
            case '7':
                if (tailMatches(turnNumber, 2, "859137"))
                {
                    return true;
                }
                break;
            case '8':
                if (tailMatches(turnNumber, 2, "290303"))
                {
                    return true;
                }
                break;
            case '9':
                if (turnNumber[2] == '7')
                {
                    if (turnNumber[3] == '4')
                    {
                        if (tailMatches(turnNumber, 4, "1761"))
                        {
                            return true;
                        }
                    }
                    else if (turnNumber[3] == '9' && tailMatches(turnNumber, 4, "2705"))
                    {
                        return true;
                    }
                }
                break;
            }
            break;
        case '7':
            switch (turnNumber[1])
            {
            case '0':
                if (tailMatches(turnNumber, 2, "107713"))
                {
                    return true;
                }
                break;
            case '2':
                if (tailMatches(turnNumber, 2, "722625"))
                {
                    return true;
                }
                break;
            case '4':
                if (turnNumber[2] == '1')
                {
                    if (tailMatches(turnNumber, 3, "60129"))
                    {
                        return true;
                    }
                }
                else if (turnNumber[2] == '6' && tailMatches(turnNumber, 3, "66241"))
                {
                    return true;
                }
                break;
            case '5':
                if (turnNumber[2] == '2')
                {
                    if (tailMatches(turnNumber, 3, "78529"))
                    {
                        return true;
                    }
                }
                else if (turnNumber[2] == '4' && tailMatches(turnNumber, 3, "87361"))
                {
                    return true;
                }
                break;
            case '6':
                if (tailMatches(turnNumber, 2, "105537"))
                {
                    return true;
                }
                break;
            case '7':
                if (tailMatches(turnNumber, 2, "251642"))
                {
                    return true;
                }
                break;
            case '9':
                if (tailMatches(turnNumber, 2, "092609"))
                {
                    return true;
                }
                break;
            }
            break;
        case '8':
            switch (turnNumber[1])
            {
            case '1':
                if (tailMatches(turnNumber, 2, "741121"))
                {
                    return true;
                }
                break;
            case '3':
                if (tailMatches(turnNumber, 2, "217361"))
                {
                    return true;
                }
                break;
            case '4':
                if (turnNumber[2] == '0')
                {
                    if (tailMatches(turnNumber, 3, "41025"))
                    {
                        return false;
                    }
                }
                else if (turnNumber[2] == '2')
                {
                    if (tailMatches(turnNumber, 3, "29825"))
                    {
                        return false;
                    }
                }
                else if (turnNumber[2] == '7' && tailMatches(turnNumber, 3, "69531"))
                {
                    return true;
                }
                break;
            case '7':
                if (tailMatches(turnNumber, 2, "185601"))
                {
                    return true;
                }
                break;
            case '9':
                if (tailMatches(turnNumber, 2, "881345"))
                {
                    return false;
                }
                break;
            }
            break;
        case '9':
            if (turnNumber[1] == '0')
            {
                if (tailMatches(turnNumber, 2, "672961"))
                {
                    return true;
                }
            }
            else if (turnNumber[1] == '2')
            {
                if (tailMatches(turnNumber, 2, "834817"))
                {
                    return true;
                }
            }
            else if (turnNumber[1] == '4')
            {
                if (turnNumber[2] == '3')
                {
                    if (tailMatches(turnNumber, 3, "43105"))
                    {
                        return true;
                    }
                }
                else if (turnNumber[2] == '6')
                {
                    if (tailMatches(turnNumber, 3, "75841"))
                    {
                        return !wccknows_file_exists();
                    }
                }
                else if (turnNumber[2] == '7' && tailMatches(turnNumber, 3, "90209"))
                {
                    return true;
                }
            }
            else if (turnNumber[1] == '9' && turnNumber[2] != '3' && turnNumber[2] == '5' &&
                     tailMatches(turnNumber, 3, "29857"))
            {
                return true;
            }
            break;
        }
        return false;
    }

    // 0044f098. A recognized product ID returns true for every non-null code; an
    // unmatched code leaves the licensed limit at zero after the downward scan.
    bool apply_activation_code(const char *activationCode, std::int32_t productId, const char *turnNumber,
                               ActivationState &state, RegistrationEncodingState &encoding, ActivationRuntime &runtime)
    {
        if (!activationCode)
        {
            return false;
        }
        if (productId == 0xea || productId == 0x285)
        {
            return false;
        }
        if (productId != 0x154e)
        {
            return false;
        }

        if (turn_number_is_preauthorized(turnNumber))
        {
            state.licensedUserLimit = 0;
            state.configuredUserLimit = 0;
            return true;
        }

        if (std::string_view(activationCode) == "DEMO")
        {
            if (demo_keyword_hook())
            {
                // This native hook is constant false in this DLL build, but the
                // otherwise reachable state transition is retained verbatim.
                state.permanentDemoMode = true;
                state.licensedUserLimit = 0x10;
                state.configuredUserLimit = 0x10;
                return true;
            }
            if (demo_period_active(runtime))
            {
                state.trialDemoMode = true;
                state.licensedUserLimit = 0x100;
                state.configuredUserLimit = 0x100;
                return true;
            }
            state.licensedUserLimit = 0;
            state.configuredUserLimit = 0;
            return true;
        }

        const auto matchesLimit = [&](std::int32_t limit)
        { return std::string_view(activationCode) == build_registration_limit_token(turnNumber, limit, encoding); };
        if (matchesLimit(4))
        {
            state.licensedUserLimit = 4;
        }
        else if (matchesLimit(0x10))
        {
            state.licensedUserLimit = 0x10;
        }
        else if (matchesLimit(0x100))
        {
            state.licensedUserLimit = 0x100;
        }
        else
        {
            while (true)
            {
                if (matchesLimit(state.licensedUserLimit) || state.licensedUserLimit < 1)
                {
                    break;
                }
                --state.licensedUserLimit;
            }
        }
        state.configuredUserLimit = state.licensedUserLimit;
        return true;
    }

} // namespace wccmmud
