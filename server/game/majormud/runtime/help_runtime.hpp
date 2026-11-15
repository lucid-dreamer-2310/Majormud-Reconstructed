#pragma once

#include <string>
#include <string_view>

namespace wccmmud::runtime
{
    class WorldRuntime;
    struct PlayerCommandHost;

    void displayPlayerHelp(WorldRuntime &world, const std::string &line, const char *topic, PlayerCommandHost &host,
                           std::string_view prefix = {});

} // namespace wccmmud::runtime
