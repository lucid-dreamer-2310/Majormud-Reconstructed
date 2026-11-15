#include "command_parser_methods.hpp"

#include <cctype>

namespace wccmmud
{
    namespace
    {

        char upper(const char value)
        {
            return static_cast<char>(std::toupper(static_cast<unsigned char>(value)));
        }

        // Once a parser has selected a unique command, every remaining input byte must
        // continue to be a prefix of its canonical tail. An empty input tail succeeds.
        bool acceptsTail(const char *command, std::size_t offset, const char *tail)
        {
            while (command[offset] != '\0' && *tail != '\0')
            {
                if (upper(command[offset]) != *tail)
                {
                    return false;
                }
                ++offset;
                ++tail;
            }
            return command[offset] == '\0';
        }

    } // namespace

    // 004116e7. The apparent tiny Ghidra body jumps into split IDA chunks; these
    // branches reproduce all of those chunks and their abbreviation boundaries.
    int parse_p_command(const char *command)
    {
        constexpr int invalid = 10;
        if (!command || command[1] == '\0')
        {
            return invalid;
        }
        switch (upper(command[1]))
        {
        case 'L':
            return acceptsTail(command, 2, "AY") ? 0x28 : invalid;
        case 'I':
            return acceptsTail(command, 2, "CKLOCK") ? 0x42 : invalid;
        case 'O':
            return acceptsTail(command, 2, "WERS") ? 0x6b : invalid;
        case 'R':
            if (command[2] == '\0')
            {
                return 0x4b;
            }
            if (upper(command[2]) != 'O')
            {
                return invalid;
            }
            if (command[3] == '\0')
            {
                return 0x4b;
            }
            if (upper(command[3]) == 'F')
            {
                return acceptsTail(command, 4, "ILE") ? 0x4b : invalid;
            }
            if (upper(command[3]) == 'M')
            {
                return acceptsTail(command, 4, "OTE") ? 0x84 : invalid;
            }
            return invalid;
        case 'U':
            if (command[2] == '\0')
            {
                return 0x61;
            }
            if (upper(command[2]) == 'N')
            {
                return acceptsTail(command, 3, "CH") ? 0x61 : invalid;
            }
            if (upper(command[2]) == 'R')
            {
                if (command[3] == '\0')
                {
                    return 0x61;
                }
                if (upper(command[3]) != 'G')
                {
                    return invalid;
                }
                if (command[4] == '\0')
                {
                    return 0x61;
                }
                if (upper(command[4]) != 'E' || command[5] != '\0')
                {
                    return invalid;
                }
                return 0x81;
            }
            return invalid;
        case 'A':
            if (command[2] == '\0')
            {
                return invalid;
            }
            if (upper(command[2]) == 'G')
            {
                return acceptsTail(command, 3, "E") ? 0x66 : invalid;
            }
            if (upper(command[2]) == 'R')
            {
                return acceptsTail(command, 3, "TY") ? 0x65 : invalid;
            }
            return invalid;
        default:
            return invalid;
        }
    }

    // 00411cb6.
    int parse_r_command(const char *command)
    {
        constexpr int invalid = 10;
        if (!command || command[1] == '\0')
        {
            return invalid;
        }
        if (upper(command[1]) == 'O')
        {
            if (command[2] == '\0')
            {
                return 0x23;
            }
            return upper(command[2]) == 'B' && command[3] == '\0' ? 0x23 : invalid;
        }
        if (upper(command[1]) != 'E' || command[2] == '\0')
        {
            return invalid;
        }
        switch (upper(command[2]))
        {
        case 'A':
            if (command[3] == '\0')
            {
                return 0x2d;
            }
            if (upper(command[3]) != 'D')
            {
                return invalid;
            }
            if (command[4] == '\0')
            {
                return 0x6e;
            }
            return upper(command[4]) == 'Y' && command[5] == '\0' ? 0x2d : invalid;
        case 'P':
            return acceptsTail(command, 3, "AY") ? 0x4f : invalid;
        case 'M':
            return acceptsTail(command, 3, "OVE") ? 0x45 : invalid;
        case 'S':
            if (command[3] == '\0')
            {
                return invalid;
            }
            if (upper(command[3]) == 'E')
            {
                return acceptsTail(command, 4, "ARCH") ? 0x76 : invalid;
            }
            if (upper(command[3]) == 'T')
            {
                return command[4] == '\0' ? 0x46 : invalid;
            }
            return invalid;
        case 'R':
            if (command[3] == '\0' || upper(command[3]) != 'O')
            {
                return invalid;
            }
            if (command[4] == '\0' || upper(command[4]) != 'L')
            {
                return invalid;
            }
            if (command[5] == '\0' || upper(command[5]) != 'L')
            {
                return invalid;
            }
            return command[6] == '\0' ? 0x31 : invalid;
        default:
            return invalid;
        }
    }

    // 00412070. This parser has several intentional overlap boundaries: S and
    // SOUTH share code 1, SE and SOUTHE... share code 6, and STATUS owns ST/STA/
    // STAT while STASH and STATLINE require their disambiguating next letter.
    int parse_s_command(const char *command)
    {
        constexpr int invalid = 10;
        if (!command)
        {
            return invalid;
        }
        if (command[1] == '\0')
        {
            return 1;
        }
        switch (upper(command[1]))
        {
        case 'A':
            return acceptsTail(command, 2, "VE") ? 0x0d : invalid;
        case 'C':
            return acceptsTail(command, 2, "AN") ? 0x3a : invalid;
        case 'E':
            if (command[2] == '\0')
            {
                return 6;
            }
            switch (upper(command[2]))
            {
            case 'A':
                return acceptsTail(command, 3, "RCH") ? 0x43 : invalid;
            case 'L':
                return acceptsTail(command, 3, "L") ? 0x26 : invalid;
            case 'T':
                return command[3] == '\0' ? 0x68 : invalid;
            default:
                return invalid;
            }
        case 'H':
            if (command[2] == '\0')
            {
                return invalid;
            }
            switch (upper(command[2]))
            {
            case 'A':
                return acceptsTail(command, 3, "RE") ? 0x7a : invalid;
            case 'O':
                return acceptsTail(command, 3, "OT") ? 0x36 : invalid;
            default:
                return invalid;
            }
        case 'M':
            return command[2] != '\0' && upper(command[2]) == 'A' && acceptsTail(command, 3, "SH") ? 0x3c : invalid;
        case 'N':
            return acceptsTail(command, 2, "EAK") ? 0x40 : invalid;
        case 'O':
        {
            if (command[2] == '\0' || upper(command[2]) != 'U' || command[3] == '\0')
            {
                return invalid;
            }
            const auto third = upper(command[3]);
            if (third == 'N')
            {
                return acceptsTail(command, 4, "D") ? 0x0f : invalid;
            }
            if (third != 'T' || command[4] == '\0' || upper(command[4]) != 'H')
            {
                return invalid;
            }
            if (command[5] == '\0')
            {
                return 1;
            }
            const auto fifth = upper(command[5]);
            if (fifth == 'E')
            {
                return acceptsTail(command, 6, "AST") ? 6 : invalid;
            }
            if (fifth == 'W')
            {
                return acceptsTail(command, 6, "EST") ? 7 : invalid;
            }
            return invalid;
        }
        case 'P':
            return acceptsTail(command, 2, "ELLS") ? 0x14 : invalid;
        case 'T':
        {
            if (command[2] == '\0')
            {
                return 0x11;
            }
            const auto second = upper(command[2]);
            if (second == 'O')
            {
                return acceptsTail(command, 3, "CK") ? 0x3b : invalid;
            }
            if (second != 'A')
            {
                return invalid;
            }
            if (command[3] == '\0')
            {
                return 0x11;
            }
            const auto third = upper(command[3]);
            if (third == 'S')
            {
                return acceptsTail(command, 4, "H") ? 0x60 : invalid;
            }
            if (third != 'T')
            {
                return invalid;
            }
            if (command[4] == '\0')
            {
                return 0x11;
            }
            const auto fourth = upper(command[4]);
            if (fourth == 'L')
            {
                return acceptsTail(command, 5, "INE") ? 0x4a : invalid;
            }
            if (fourth == 'U')
            {
                return acceptsTail(command, 5, "S") ? 0x11 : invalid;
            }
            return invalid;
        }
        case 'U':
            if (command[2] == '\0' || upper(command[2]) != 'I' || command[3] == '\0' || upper(command[3]) != 'C' ||
                command[4] == '\0' || upper(command[4]) != 'I' || command[5] == '\0' || upper(command[5]) != 'D' ||
                command[6] == '\0' || upper(command[6]) != 'E')
            {
                return invalid;
            }
            return command[7] == '\0' ? 0x2c : invalid;
        case 'W':
            return command[2] == '\0' ? 7 : invalid;
        case 'Y':
            return acceptsTail(command, 2, "SOP") ? 0x57 : invalid;
        default:
            return invalid;
        }
    }

    // 00412b7e.
    int parse_t_command(const char *command)
    {
        constexpr int invalid = 10;
        if (!command || command[1] == '\0')
        {
            return invalid;
        }
        switch (upper(command[1]))
        {
        case 'A':
            if (command[2] == '\0')
            {
                return invalid;
            }
            if (upper(command[2]) == 'K')
            {
                return acceptsTail(command, 3, "E") ? 0x37 : invalid;
            }
            if (upper(command[2]) == 'L')
            {
                return acceptsTail(command, 3, "K") ? 0x39 : invalid;
            }
            if (upper(command[2]) == 'M')
            {
                return acceptsTail(command, 3, "E") ? 0x1d : invalid;
            }
            return invalid;
        case 'E':
            return acceptsTail(command, 2, "XT") ? 0x48 : invalid;
        case 'H':
            return acceptsTail(command, 2, "ROW") ? 0x21 : invalid;
        case 'O':
            return acceptsTail(command, 2, "PTEN") ? 0x33 : invalid;
        case 'R':
            if (upper(command[2]) != 'A' || command[3] == '\0')
            {
                return invalid;
            }
            if (upper(command[3]) == 'C')
            {
                return acceptsTail(command, 4, "K") ? 0x1c : invalid;
            }
            if (upper(command[3]) == 'I')
            {
                return acceptsTail(command, 4, "N") ? 0x64 : invalid;
            }
            return invalid;
        default:
            return invalid;
        }
    }

    // 00412f4c. U/UP is the upward direction. UN commands need their third
    // letter; US and USE both select the item-use command.
    int parse_u_command(const char *command)
    {
        constexpr int invalid = 10;
        if (!command)
        {
            return invalid;
        }
        if (command[1] == '\0')
        {
            return 8;
        }
        switch (upper(command[1]))
        {
        case 'P':
            return command[2] == '\0' ? 8 : invalid;
        case 'S':
            return command[2] == '\0' || (upper(command[2]) == 'E' && command[3] == '\0') ? 0x16 : invalid;
        case 'N':
            if (command[2] == '\0')
            {
                return invalid;
            }
            switch (upper(command[2]))
            {
            case 'I':
                return acceptsTail(command, 3, "NVITE") ? 0x5d : invalid;
            case 'R':
                return acceptsTail(command, 3, "EADY") ? 0x2f : invalid;
            case 'S':
                return acceptsTail(command, 3, "TOCK") ? 0x86 : invalid;
            default:
                return invalid;
            }
        default:
            return invalid;
        }
    }

    // 0041325d. This parser accepts prefixes after its disambiguating letters,
    // including WEAL for WEALTH and WIE for WIELD.
    int parse_w_command(const char *command)
    {
        constexpr int invalid = 10;
        if (!command)
        {
            return invalid;
        }
        if (command[1] == '\0')
        {
            return 3;
        }
        switch (upper(command[1]))
        {
        case 'E':
            if (command[2] == '\0')
            {
                return invalid;
            }
            switch (upper(command[2]))
            {
            case 'A':
                if (command[3] == '\0')
                {
                    return 0x2e;
                }
                switch (upper(command[3]))
                {
                case 'R':
                    return command[4] == '\0' ? 0x2e : invalid;
                case 'L':
                    return acceptsTail(command, 4, "TH") ? 0x7b : invalid;
                default:
                    return invalid;
                }
            case 'S':
                return upper(command[3]) == 'T' && command[4] == '\0' ? 3 : invalid;
            default:
                return invalid;
            }
        case 'H':
            if (command[2] == '\0')
            {
                return invalid;
            }
            switch (upper(command[2]))
            {
            case 'I':
                return acceptsTail(command, 3, "SPER") ? 0x29 : invalid;
            case 'O':
                return command[3] == '\0' ? 0x3a : invalid;
            default:
                return invalid;
            }
        case 'I':
            if (command[2] == '\0')
            {
                return invalid;
            }
            switch (upper(command[2]))
            {
            case 'E':
                return acceptsTail(command, 3, "LD") ? 99 : invalid;
            case 'T':
                return acceptsTail(command, 3, "HDRAW") ? 0x4d : invalid;
            default:
                return invalid;
            }
        default:
            return invalid;
        }
    }

} // namespace wccmmud
