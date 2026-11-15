#pragma once
#include "player_command_runtime.hpp"
#include <string>
#include <string_view>

namespace wccmmud::runtime
{
    // These functions borrow the caller's PRF; the native caller decides when to send.
    void appendOriginalTextMessage(std::string &output, int number, std::string_view substitution = {});
    void displaySharedMainMenu(WorldRuntime &world, int user, PlayerCommandHost &host, std::string &output);
    std::uint32_t handleSharedMainMenuInput(WorldRuntime &world, const std::string &line, RandomSource &random,
                                            PlayerCommandHost &host);
    // A paused imported listing consumes bare keys before module/menu input.
    void continueSharedReleaseListing(std::string_view key, PlayerCommandHost &host);
    // Dispatch one installed user-xref poll callback from a menu host tick.
    void pollSharedUserXref(WorldRuntime &world, PlayerCommandHost &host);
} // namespace wccmmud::runtime
