#include "main_command_parser.hpp"

#include "command_parser_methods.hpp"

#include <cctype>
#include <cstddef>

namespace wccmmud
{
    namespace
    {

        constexpr std::int32_t invalidCommand = 10;

        int upper(char value)
        {
            return std::toupper(static_cast<unsigned char>(value));
        }

        int forcedUpper(char value)
        {
            // Native sometimes calls the CRT even when the result cannot affect the
            // final command code. Retain those calls in optimized builds.
            int (*volatile convert)(int) = std::toupper;
            return convert(static_cast<unsigned char>(value));
        }

        // The native spelling trees allow termination after a command has been
        // selected, but reject a mismatched byte or a tail beyond the full spelling.
        void validateTail(std::int32_t &number, const char *word, std::size_t offset, const char *expected)
        {
            while (word[offset] != '\0')
            {
                if (*expected == '\0' || upper(word[offset]) != *expected)
                {
                    number = invalidCommand;
                    return;
                }
                ++offset;
                ++expected;
            }
        }

        // loc_40e928. BO/BOR/BORR/BORRO/BORROW all select BORROW. The terminal
        // condition reads +8 after +6; it neither validates nor reads +7.
        void validateBorrowTail(std::int32_t &number, const char *word)
        {
            constexpr char tail[] = "RROW";
            for (std::size_t offset = 2; offset < 6; ++offset)
            {
                if (word[offset] == '\0')
                {
                    return;
                }
                if (upper(word[offset]) != tail[offset - 2])
                {
                    number = invalidCommand;
                    return;
                }
            }
            // TODO: fix only in a separate compatibility-reviewed layer. Byte 8 may
            // follow the NUL at byte 7, so its backing storage affects recognition.
            if (word[6] != '\0' && word[8] != '\0')
            {
                number = invalidCommand;
            }
        }

        void validateKillTail(std::int32_t &number, const char *word)
        {
            // TODO: native behavior: the DLL contains an extra L and later tests the
            // O byte again as W. Preserve the failed KILLBLOW spelling and prefixes
            // of KILLLBLO rather than interpreting the intended command name.
            constexpr char tail[] = "LLBLO";
            for (std::size_t offset = 3; offset < 8; ++offset)
            {
                if (word[offset] == '\0')
                {
                    return;
                }
                if (upper(word[offset]) != tail[offset - 3])
                {
                    number = invalidCommand;
                    return;
                }
            }
            if (word[8] != '\0')
            {
                if (forcedUpper(word[7]) == 'W')
                {
                    if (word[8] != '\0')
                    {
                        number = invalidCommand;
                    }
                }
                else
                {
                    number = invalidCommand;
                }
            }
        }

    } // namespace

    // 0040dd44. The A/B/G branches include jump-table chunks omitted from
    // Ghidra's main pseudocode. Command numbers are the DLL dispatch values.
    std::uint32_t parse_command(std::int32_t &number, const char *word)
    {
        number = invalidCommand;
        if (word[0] == '\0')
        {
            return 0;
        }

        switch (upper(word[0]))
        {
        case '\'':
        case '-':
            number = 0x2b;
            break;
        case '/':
            number = 0x29;
            break;
        case '>':
            number = 0x7d;
            break;
        case '?':
            number = 0x0c;
            if (word[1] != '\0')
            {
                number = invalidCommand;
            }
            break;
        case 'A':
            number = 0x0b;
            if (word[1] == '\0')
            {
                break;
            }
            switch (upper(word[1]))
            {
            case 'T':
                validateTail(number, word, 2, "TACK");
                break;
            case 'C':
                number = 0x7c;
                validateTail(number, word, 2, "TION");
                break;
            case 'U':
                // AU still carries A's ATTACK code; AUC and AUT disambiguate it.
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'C':
                    number = 0x80;
                    validateTail(number, word, 3, "TION");
                    break;
                case 'T':
                    number = 0x56;
                    validateTail(number, word, 3, "OCOMBAT");
                    break;
                default:
                    number = invalidCommand;
                    break;
                }
                break;
            case 'P':
                number = 0x7f;
                validateTail(number, word, 2, "PRAISE");
                break;
            case 'L':
                number = 0x58;
                validateTail(number, word, 2, "LOUT");
                break;
            case 'I':
                number = 0x54;
                validateTail(number, word, 2, "D");
                break;
            case 'S':
                number = 0x73;
                validateTail(number, word, 2, "K");
                break;
            case 'R':
                number = 0x62;
                validateTail(number, word, 2, "M");
                break;
            case 'A':
                number = 0x58;
                if (word[2] != '\0')
                {
                    number = invalidCommand;
                }
                break;
            default:
                number = invalidCommand;
                break;
            }
            break;
        case 'B':
            if (word[1] == '\0')
            {
                break;
            }
            switch (upper(word[1]))
            {
            case 'A':
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'C':
                    if (word[3] == '\0' || upper(word[3]) != 'K')
                    {
                        break;
                    }
                    if (word[4] == '\0')
                    {
                        break;
                    }
                    switch (upper(word[4]))
                    {
                    case 'R':
                        number = 0x5e;
                        validateTail(number, word, 5, "ANK");
                        break;
                    case 'S':
                        number = 0x3e;
                        validateTail(number, word, 5, "TAB");
                        break;
                    default:
                        break;
                    }
                    break;
                case 'L':
                    number = 0x50;
                    validateTail(number, word, 3, "ANCE");
                    break;
                case 'N':
                    number = 0x50;
                    validateTail(number, word, 3, "KBOOK");
                    break;
                case 'S':
                    number = 0x58;
                    validateTail(number, word, 3, "H");
                    break;
                default:
                    break;
                }
                break;
            case 'O':
                number = 0x4e;
                validateBorrowTail(number, word);
                break;
            case 'R':
                if (word[2] == '\0')
                {
                    number = 0x2b;
                    break;
                }
                switch (upper(word[2]))
                {
                case 'E':
                    number = 0x53;
                    validateTail(number, word, 3, "AK");
                    break;
                case 'I':
                    number = 0x47;
                    validateTail(number, word, 3, "EF");
                    break;
                case 'O':
                    number = 0x2b;
                    if (word[3] == '\0')
                    {
                        break;
                    }
                    if (upper(word[3]) != 'A')
                    {
                        number = invalidCommand;
                        break;
                    }
                    if (word[4] == '\0')
                    {
                        break;
                    }
                    if (upper(word[4]) != 'D')
                    {
                        number = invalidCommand;
                        break;
                    }
                    if (word[5] == '\0')
                    {
                        break;
                    }
                    switch (upper(word[5]))
                    {
                    case 'C':
                        validateTail(number, word, 6, "AST");
                        break;
                    case 'G':
                        number = 0x72;
                        validateTail(number, word, 6, "ANG");
                        break;
                    default:
                        number = invalidCommand;
                        break;
                    }
                    break;
                default:
                    break;
                }
                break;
            case 'U':
                number = 0x25;
                validateTail(number, word, 2, "Y");
                break;
            case 'S':
                number = 0x3e;
                if (word[2] != '\0')
                {
                    number = invalidCommand;
                }
                break;
            case 'G':
                number = 0x72;
                if (word[2] != '\0')
                {
                    number = invalidCommand;
                }
                break;
            default:
                break;
            }
            break;
        case 'C':
            if (word[1] == '\0')
            {
                number = 0x1f;
                break;
            }
            switch (upper(word[1]))
            {
            case 'A':
                number = 0x1f;
                validateTail(number, word, 2, "ST");
                break;
            case 'L':
                number = 0x52;
                validateTail(number, word, 2, "OSE");
                break;
            case 'R':
                number = 0x70;
                validateTail(number, word, 2, "EATE");
                break;
            default:
                break;
            }
            break;
        case 'D':
            if (word[1] == '\0')
            {
                number = 9;
                break;
            }
            switch (upper(word[1]))
            {
            case 'E':
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'F':
                    number = 0x59;
                    validateTail(number, word, 3, "END");
                    break;
                case 'M':
                    number = 0x85;
                    validateTail(number, word, 3, "OTE");
                    break;
                case 'P':
                    number = 0x4c;
                    validateTail(number, word, 3, "OSIT");
                    break;
                default:
                    break;
                }
                break;
            case 'I':
                number = 0x44;
                if (word[2] == '\0')
                {
                    break;
                }
                if (upper(word[2]) != 'S')
                {
                    number = invalidCommand;
                    break;
                }
                if (word[3] == '\0')
                {
                    break;
                }
                switch (upper(word[3]))
                {
                case 'A':
                    validateTail(number, word, 4, "RM");
                    break;
                case 'B':
                    number = 0x75;
                    validateTail(number, word, 4, "AND");
                    break;
                case 'M':
                    number = 0x6f;
                    validateTail(number, word, 4, "ISS");
                    break;
                default:
                    number = invalidCommand;
                    break;
                }
                break;
            case 'O':
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'N':
                    number = 0x27;
                    validateTail(number, word, 3, "ATE");
                    break;
                case 'W':
                    number = 9;
                    validateTail(number, word, 3, "N");
                    break;
                default:
                    break;
                }
                break;
            case 'R':
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'A':
                    number = 0x55;
                    validateTail(number, word, 3, "G");
                    break;
                case 'I':
                    number = 0x19;
                    validateTail(number, word, 3, "NK");
                    break;
                case 'O':
                    number = 0x1b;
                    validateTail(number, word, 3, "P");
                    break;
                default:
                    break;
                }
                break;
            default:
                break;
            }
            break;
        case 'E':
            if (word[1] == '\0')
            {
                number = 2;
                break;
            }
            switch (upper(word[1]))
            {
            case 'A':
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'S':
                    number = 2;
                    validateTail(number, word, 3, "T");
                    break;
                case 'T':
                    number = 0x18;
                    if (word[3] != '\0')
                    {
                        number = invalidCommand;
                    }
                    break;
                default:
                    break;
                }
                break;
            case 'Q':
                number = 0x5b;
                validateTail(number, word, 2, "UIP");
                break;
            case 'X':
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'I':
                    number = 0x49;
                    validateTail(number, word, 3, "TS");
                    break;
                case 'P':
                    number = 0x6a;
                    validateTail(number, word, 3, "ERIENCE");
                    break;
                default:
                    break;
                }
                break;
            default:
                break;
            }
            break;
        case 'F':
            if (word[1] == '\0')
            {
                break;
            }
            switch (upper(word[1]))
            {
            case 'E':
                number = 0x71;
                validateTail(number, word, 2, "EDBACK");
                break;
            case 'I':
                number = 0x22;
                validateTail(number, word, 2, "RE");
                break;
            case 'O':
                number = 0x30;
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'L':
                    validateTail(number, word, 3, "LOW");
                    break;
                case 'R':
                    number = invalidCommand;
                    if (word[3] == '\0')
                    {
                        break;
                    }
                    switch (upper(word[3]))
                    {
                    case 'C':
                        number = 0x58;
                        validateTail(number, word, 4, "E");
                        break;
                    case 'G':
                        number = 0x77;
                        if (word[4] == '\0')
                        {
                            break;
                        }
                        switch (upper(word[4]))
                        {
                        case 'E':
                            number = 0x83;
                            validateTail(number, word, 5, "T");
                            break;
                        case 'I':
                            validateTail(number, word, 5, "VE");
                            break;
                        default:
                            number = invalidCommand;
                            break;
                        }
                        break;
                    default:
                        break;
                    }
                    break;
                default:
                    number = invalidCommand;
                    break;
                }
                break;
            case 'R':
                number = 0x5f;
                validateTail(number, word, 2, "ONTRANK");
                break;
            default:
                break;
            }
            break;
        case 'G':
            if (word[1] == '\0')
            {
                number = 0x1a;
                break;
            }
            switch (upper(word[1]))
            {
            case 'B':
                number = 0x72;
                if (word[2] != '\0')
                {
                    // 0040fe24 discards the result but still performs the call.
                    // A volatile function pointer prevents the compiler from
                    // deleting this call as an unused pure CRT expression.
                    (void)forcedUpper(word[2]);
                    number = invalidCommand;
                }
                break;
            case 'E':
                number = 0x1a;
                validateTail(number, word, 2, "T");
                break;
            case 'I':
                number = 0x20;
                validateTail(number, word, 2, "VE");
                break;
            case 'U':
                number = 0x3f;
                validateTail(number, word, 2, "ARD");
                break;
            case 'L':
                if (word[2] == '\0')
                {
                    break;
                }
                number = 0x82;
                validateTail(number, word, 2, "OBAL");
                break;
            case 'O':
                if (word[2] == '\0' || upper(word[2]) != 'S')
                {
                    break;
                }
                number = 0x7e;
                validateTail(number, word, 3, "SIP");
                break;
            case 'R':
                number = 0x74;
                validateTail(number, word, 2, "EET");
                break;
            default:
                break;
            }
            break;
        case 'H':
            if (word[1] == '\0')
            {
                break;
            }
            switch (upper(word[1]))
            {
            case 'E':
                if (word[2] == '\0')
                {
                    number = 0x12;
                    break;
                }
                switch (upper(word[2]))
                {
                case 'A':
                    number = 0x12;
                    validateTail(number, word, 3, "LTH");
                    break;
                case 'L':
                    number = 0x0c;
                    validateTail(number, word, 3, "P");
                    break;
                default:
                    break;
                }
                break;
            case 'I':
                if (word[2] == '\0' || upper(word[2]) != 'D')
                {
                    break;
                }
                number = 0x41;
                validateTail(number, word, 3, "E");
                break;
            case 'U':
                number = 0x6d;
                validateTail(number, word, 2, "NT");
                break;
            default:
                break;
            }
            break;
        case 'I':
            if (word[1] == '\0')
            {
                number = 0x13;
                break;
            }
            switch (upper(word[1]))
            {
            case 'D':
                number = 0x32;
                validateTail(number, word, 2, "ENTITY");
                break;
            case 'N':
                if (word[2] == '\0' || upper(word[2]) != 'V')
                {
                    break;
                }
                if (word[3] == '\0')
                {
                    break;
                }
                switch (upper(word[3]))
                {
                case 'E':
                    number = 0x13;
                    validateTail(number, word, 4, "NTORY");
                    break;
                case 'I':
                    number = 0x5c;
                    validateTail(number, word, 4, "TE");
                    break;
                case 'O':
                    number = 0x6c;
                    validateTail(number, word, 4, "KE");
                    break;
                default:
                    break;
                }
                break;
            default:
                break;
            }
            break;
        case 'J':
            if (word[1] == '\0')
            {
                break;
            }
            switch (upper(word[1]))
            {
            case 'O':
                number = 0x2a;
                validateTail(number, word, 2, "IN");
                break;
            case 'U':
                number = 0x69;
                validateTail(number, word, 2, "MPKICK");
                break;
            default:
                break;
            }
            break;
        case 'K':
            if (word[1] == '\0')
            {
                break;
            }
            switch (upper(word[1]))
            {
            case 'E':
                number = 0x17;
                validateTail(number, word, 2, "YS");
                break;
            case 'I':
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'C':
                    number = 0x5a;
                    validateTail(number, word, 3, "K");
                    break;
                case 'L':
                    number = 0x3d;
                    validateKillTail(number, word);
                    break;
                default:
                    break;
                }
                break;
            default:
                break;
            }
            break;
        case 'L':
            if (word[1] == '\0')
            {
                number = 0x0e;
                break;
            }
            switch (upper(word[1]))
            {
            case 'E':
                number = 0x38;
                validateTail(number, word, 2, "AVE");
                break;
            case 'I':
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'G':
                    number = 0x15;
                    validateTail(number, word, 3, "HT");
                    break;
                case 'S':
                    number = 0x24;
                    validateTail(number, word, 3, "T");
                    break;
                default:
                    break;
                }
                break;
            case 'O':
                number = 0x0e;
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'C':
                    number = 0x67;
                    validateTail(number, word, 3, "K");
                    break;
                case 'O':
                    validateTail(number, word, 3, "K");
                    break;
                default:
                    number = invalidCommand;
                    break;
                }
                break;
            default:
                break;
            }
            break;
        case 'M':
            if (word[1] == '\0')
            {
                break;
            }
            switch (upper(word[1]))
            {
            case 'A':
                number = 0x10;
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'P':
                    if (word[3] != '\0')
                    {
                        number = invalidCommand;
                    }
                    break;
                case 'R':
                    number = 0x87;
                    validateTail(number, word, 3, "KUP");
                    break;
                default:
                    number = invalidCommand;
                    break;
                }
                break;
            case 'E':
                number = 0x1e;
                if (word[2] == '\0')
                {
                    break;
                }
                switch (upper(word[2]))
                {
                case 'D':
                    number = 0x88;
                    validateTail(number, word, 3, "ITATE");
                    break;
                case 'S':
                    validateTail(number, word, 3, "MERIZE");
                    break;
                default:
                    number = invalidCommand;
                    break;
                }
                break;
            case 'I':
                number = 0x78;
                validateTail(number, word, 2, "DRANK");
                break;
            default:
                break;
            }
            break;
        case 'N':
            if (word[1] == '\0')
            {
                number = 0;
                break;
            }
            switch (upper(word[1]))
            {
            case 'E':
                number = 4;
                if (word[2] != '\0')
                {
                    number = invalidCommand;
                }
                break;
            case 'W':
                number = 5;
                if (word[2] != '\0')
                {
                    number = invalidCommand;
                }
                break;
            case 'O':
                if (word[2] == '\0' || upper(word[2]) != 'R')
                {
                    break;
                }
                if (word[3] == '\0' || upper(word[3]) != 'T')
                {
                    break;
                }
                if (word[4] == '\0' || upper(word[4]) != 'H')
                {
                    break;
                }
                if (word[5] == '\0')
                {
                    number = 0;
                    break;
                }
                switch (upper(word[5]))
                {
                case 'E':
                    number = 4;
                    validateTail(number, word, 6, "AST");
                    break;
                case 'W':
                    number = 5;
                    validateTail(number, word, 6, "EST");
                    break;
                default:
                    break;
                }
                break;
            default:
                break;
            }
            break;
        case 'O':
            if (word[1] == '\0')
            {
                break;
            }
            switch (upper(word[1]))
            {
            case 'P':
                number = 0x51;
                validateTail(number, word, 2, "EN");
                break;
            case 'R':
                if (word[2] == '\0' || upper(word[2]) != 'D')
                {
                    break;
                }
                number = 0x25;
                validateTail(number, word, 3, "ER");
                break;
            default:
                break;
            }
            break;
        case 'P':
            number = parse_p_command(word);
            break;
        case 'Q':
            number = 0x34;
            if (word[1] == '\0')
            {
                number = 0x79;
                break;
            }
            if (upper(word[1]) != 'U')
            {
                number = invalidCommand;
                break;
            }
            if (word[2] == '\0')
            {
                break;
            }
            if (upper(word[2]) != 'I')
            {
                number = invalidCommand;
                break;
            }
            if (word[3] == '\0')
            {
                break;
            }
            switch (upper(word[3]))
            {
            case 'E':
                validateTail(number, word, 4, "T");
                break;
            case 'T':
                number = 0x79;
                if (word[4] != '\0')
                {
                    number = invalidCommand;
                }
                break;
            default:
                number = invalidCommand;
                break;
            }
            break;
        case 'R':
            number = parse_r_command(word);
            break;
        case 'S':
            number = parse_s_command(word);
            break;
        case 'T':
            number = parse_t_command(word);
            break;
        case 'U':
            number = parse_u_command(word);
            break;
        case 'V':
            if (word[1] == '\0' || upper(word[1]) != 'E')
            {
                break;
            }
            if (word[2] == '\0' || upper(word[2]) != 'R')
            {
                break;
            }
            if (word[3] == '\0')
            {
                break;
            }
            switch (upper(word[3]))
            {
            case 'B':
            {
                // The final overwrite must not let optimization erase the
                // original suffix reads and CRT calls at 0041163a..0041169d.
                void (*volatile validate)(std::int32_t &, const char *, std::size_t, const char *) = validateTail;
                validate(number, word, 4, "OSE");
                // TODO: native behavior at 004116a3: even a suffix failure is
                // overwritten by VERBOSE. All strings starting VERB are accepted.
                number = 0x35;
                break;
            }
            case 'S':
                number = 0x89;
                break; // VERS ignores the remaining suffix
            default:
                break;
            }
            break;
        case 'W':
            number = parse_w_command(word);
            break;
        default:
            break;
        }

        return number != invalidCommand ? 1U : 0U;
    }

} // namespace wccmmud
