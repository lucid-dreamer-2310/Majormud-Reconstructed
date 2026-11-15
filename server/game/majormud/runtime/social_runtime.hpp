#pragma once

#include "forget_methods.hpp"
#include "game_methods.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace wccmmud::runtime
{

    class WorldRuntime;

    struct SocialPeer
    {
            PlayerRecord *player = nullptr;
            std::string *output = nullptr;
    };

    // Peers use stable terminal slots; holes are empty. currentUser selects the sender.
    // The callbacks preserve the host's terminal conversion and native prompt.
    bool handleSocialCommand(WorldRuntime &world, std::vector<SocialPeer> &peers, int command, const std::string &input,
                             const std::function<std::string(std::string_view)> &terminal,
                             const std::function<std::string(int)> &prompt, const ForgetLists &forgottenUsers,
                             int currentUser = 0);

} // namespace wccmmud::runtime
