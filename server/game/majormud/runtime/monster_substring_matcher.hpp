#pragma once

#include "support_methods.hpp"
#include "world_runtime.hpp"

#include <cstring>

namespace wccmmud::runtime
{

    // Supplied Worldgroup SAMEIN.C tries each name suffix with sameto. The native
    // find_monster_in_memory helper uses this imported matcher on cache names.
    class MonsterSubstringMatcher final : public MonsterNameMatcher
    {
        public:
            explicit MonsterSubstringMatcher(WorldRuntime &world) : world_(world)
            {
            }

            std::int16_t samein(const char *query, const char *name) override
            {
                const auto queryLength = std::strlen(query);
                const auto nameLength = std::strlen(name);
                if (queryLength > nameLength)
                {
                    return 0;
                }
                for (std::size_t offset = 0; offset <= nameLength - queryLength; ++offset)
                {
                    if (world_.sameto(query, name + offset) != 0)
                    {
                        return 1;
                    }
                }
                return 0;
            }

        private:
            WorldRuntime &world_;
    };

} // namespace wccmmud::runtime
