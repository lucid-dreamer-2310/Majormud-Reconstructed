#pragma once

#include <string>

namespace wccmmud
{
    class RandomSource;

    namespace runtime
    {
        class WorldRuntime;
        struct PlayerCommandHost;

        // Original 00420f9e, called after the medium character and monster starts.
        void tickWorldAutoplay(WorldRuntime &, RandomSource &, PlayerCommandHost &, std::string &pendingOutput);
    } // namespace runtime
} // namespace wccmmud
