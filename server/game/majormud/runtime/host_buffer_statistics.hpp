#pragma once

#include "world_runtime.hpp"

#include <cstdint>

namespace wccmmud::runtime
{

    inline BufferStatisticsCaches worldBufferCaches(WorldRuntime &world)
    {
        return {world.roomCache,  world.itemCache,  world.monsterCache, world.knownMonsterCache,
                world.spellCache, world.classCache, world.raceCache,    world.shopCache};
    }

    class HostBufferStatisticsClock final : public BufferStatisticsClock
    {
        public:
            explicit HostBufferStatisticsClock(const WorldRuntime &world) : world_(world)
            {
            }

            std::uint32_t hrtval() override
            {
                // Use the same imported-clock view as SYSOP BUFFERS, which shares
                // startedAt with ordinary input and BUY diagnostics.
                return static_cast<std::uint32_t>((world_.elapsedMilliseconds * std::uint64_t{65536}) / 1000);
            }

        private:
            const WorldRuntime &world_;
    };

} // namespace wccmmud::runtime
