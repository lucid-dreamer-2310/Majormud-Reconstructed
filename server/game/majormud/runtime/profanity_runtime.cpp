#include "profanity_runtime.hpp"

#include <array>
#include <cctype>
#include <string_view>

namespace wccmmud::runtime
{
    namespace
    {

        struct ProfanityEntry
        {
                std::string_view word;
                int level;
        };

        // SRC/api/gcommlib/PROFAN.C revision 2 stores the first letter in the bucket
        // index and the remaining letters followed by a severity byte. Spellings,
        // ordering and levels are retained here; the readable representation differs.
        constexpr std::array<ProfanityEntry, 55> entries{{
            {"anal", 1},     {"asshol", 3}, {"asswipe", 3}, {"ass", 1},     {"blow", 1},     {"bitch", 1},
            {"bosom", 2},    {"bowel", 2},  {"breast", 1},  {"clitor", 2},  {"cock", 1},     {"crap", 1},
            {"crotch", 1},   {"cum", 1},    {"cunnil", 3},  {"cunt", 3},    {"dick", 1},     {"ejacu", 2},
            {"erect", 1},    {"faggot", 3}, {"fart", 1},    {"feca", 2},    {"fellatio", 2}, {"fondl", 2},
            {"foreskin", 2}, {"fuck", 3},   {"fvck", 3},    {"gay", 1},     {"hardon", 3},   {"homo", 1},
            {"jerk", 1},     {"jew", 1},    {"lick", 1},    {"masturb", 3}, {"member", 1},   {"nippl", 2},
            {"orgasm", 2},   {"pee", 1},    {"penis", 2},   {"piss", 2},    {"prick", 1},    {"pubic", 2},
            {"pussy", 2},    {"queer", 3},  {"scrotum", 2}, {"shit", 3},    {"suck", 1},     {"turd", 1},
            {"twat", 1},     {"urinat", 2}, {"urine", 1},   {"uterus", 2},  {"vagina", 2},   {"vulva", 2},
            {"whore", 2},
        }};

        unsigned char folded(unsigned char value) noexcept
        {
            return static_cast<unsigned char>(std::tolower(value));
        }

    } // namespace

    int ProfanityFilter::match(const char *text) noexcept
    {
        int highest = 0;
        for (const char *start = text; *start != '\0'; ++start)
        {
            const auto first = folded(static_cast<unsigned char>(*start));
            if (first < 'a' || first > 'z')
            {
                continue;
            }
            for (const auto &entry : entries)
            {
                if (static_cast<unsigned char>(entry.word.front()) != first)
                {
                    continue;
                }
                const char *source = start + 1;
                bool matches = true;
                for (std::size_t index = 1; index < entry.word.size(); ++index)
                {
                    unsigned char sourceCharacter = 0;
                    do
                    {
                        sourceCharacter = static_cast<unsigned char>(*source++);
                        if (sourceCharacter == '\0' || sourceCharacter == ' ')
                        {
                            matches = false;
                            break;
                        }
                        sourceCharacter = folded(sourceCharacter);
                    } while (sourceCharacter < 'a' || sourceCharacter > 'z');
                    if (!matches || sourceCharacter != static_cast<unsigned char>(entry.word[index]))
                    {
                        matches = false;
                        break;
                    }
                }
                if (matches && highest < entry.level)
                {
                    highest = entry.level;
                    lastMatch_ = start;
                }
            }
        }
        return highest;
    }

} // namespace wccmmud::runtime
