#pragma once

#include "world_runtime.hpp"

namespace wccmmud::runtime
{
    struct PlayerCommandHost;

    std::uint32_t handleQuarter4Command(WorldRuntime &world, PlayerRecord &player, int code, const std::string &line,
                                        PlayerCommandHost &host);
    std::uint32_t handleQuarter4Forget(WorldRuntime &world, int user, const std::string &line, PlayerCommandHost &host);
    void displayQuarter4Party(WorldRuntime &world, int user, PlayerCommandHost &host);
    void displayQuarter4Actions(WorldRuntime &world, PlayerCommandHost &host);
    std::uint32_t handleQuarter4Emote(WorldRuntime &world, const std::string &line, PlayerCommandHost &host);
    std::uint32_t handleQuarter4Sysop(WorldRuntime &world, PlayerRecord &player, const std::string &line,
                                      RandomSource &random, PlayerCommandHost &host, std::string &pendingOutput);
    std::uint32_t broadcastQuarter4Room(WorldRuntime &world, std::string_view bytes, std::uint32_t map,
                                        std::uint32_t room, int first, int second, int visibility, std::uint8_t blind,
                                        std::uint8_t prompt, std::uint8_t colour, PlayerCommandHost &host);
    std::uint32_t broadcastQuarter4Game(WorldRuntime &world, std::string_view bytes, int excluded,
                                        std::uint32_t blockedFlags, std::uint8_t prompt, std::uint8_t colour,
                                        PlayerCommandHost &host);
    void broadcastQuarter4Gang(WorldRuntime &world, std::string_view bytes, const char *name, PlayerCommandHost &host);
    void removeQuarter4Gang(WorldRuntime &world, int user, const char *name, PlayerCommandHost &host);
} // namespace wccmmud::runtime
