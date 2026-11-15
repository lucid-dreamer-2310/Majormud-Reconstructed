#include "direction_aliases.hpp"

#include "game_methods.hpp"

#include <cstring>

namespace wccmmud
{
    namespace
    {

        struct AliasBytes
        {
                char text[3][kDirectionCount][12] = {
                    {"n \borth", "s \bouth", "e \bast", "w \best", "n \bortheast", "n \borthwest", "s \boutheast",
                     "s \bouthwest", "u \bp", "d \bown"},
                    {"no \brth", "so \buth", "ea \bst", "we \bst", "no \brtheast", "no \brthwest", "so \butheast",
                     "so \buthwest", "up \b", "do \bwn"},
                    {"nor \bth", "sou \bth", "eas \bt", "wes \bt", "nor \btheast", "nor \bthwest", "sou \btheast",
                     "sou \bthwest", "up  \b", "dow \bn"}};
        };

        AliasBytes aliases;

        class SharedAliases final : public DirectionAliasRuntime
        {
            public:
                void setAliasCharacter(std::size_t table, std::size_t direction, std::size_t byte, char value) override
                {
                    aliases.text[table][direction][byte] = value;
                }
        };

    } // namespace

    const char *direction_name(std::size_t direction, std::size_t table)
    {
        return aliases.text[table][direction];
    }

    DirectionAliasRuntime &shared_direction_aliases()
    {
        static SharedAliases runtime;
        return runtime;
    }

    void reset_direction_aliases()
    {
        const AliasBytes initial;
        std::memcpy(&aliases, &initial, sizeof aliases);
    }

    void randomize_direction_aliases(RandomSource &random, DirectionAliasRuntime &runtime)
    {
        for (std::size_t direction = 0; direction < kDirectionCount; ++direction)
        {
            runtime.setAliasCharacter(0, direction, 1, static_cast<char>(random.genrdn('A', 'Z')));
            runtime.setAliasCharacter(1, direction, 2, static_cast<char>(random.genrdn('A', 'Z')));
            runtime.setAliasCharacter(2, direction, 3, static_cast<char>(random.genrdn('A', 'Z')));
        }
    }

} // namespace wccmmud
