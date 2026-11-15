#pragma once
#include <cstdint>
#include <memory>

namespace wccmmud
{
    class RandomSource;
    class RestockRuntime;

    namespace runtime
    {
        class WorldRuntime;
        struct PlayerCommandHost;
        std::unique_ptr<RestockRuntime> makeWorldRestockRuntime(WorldRuntime &, RandomSource &, PlayerCommandHost &);
        void initializeWorldRestocking(WorldRuntime &world, RandomSource &random);
        // One native stage-0 shop callback; the preload routine owns the 0..199 loop.
        void initializeWorldRestockingShop(WorldRuntime &world, RandomSource &random, std::uint32_t shop);
        void tickWorldRestocking(WorldRuntime &world, RandomSource &random);
    } // namespace runtime
} // namespace wccmmud
