#include "remote_request_methods.hpp"

#include <cstdlib>

namespace wccmmud
{

    // 0046e4e1. A scan reply falls through to the muduser comparison, then to
    // rejectRequest. This seemingly contradictory pair is present in the DLL.
    void handle_remote_read_request(char *requestBuffer, ActiveUserListState &listState, RemoteRequestRuntime &runtime)
    {
        const int user = runtime.currentUser();
        runtime.setRequestMessageBlock();
        if (runtime.standardMessageCheck(10))
        {
            const char *command = runtime.convertRequestToText(requestBuffer);
            if (runtime.moduleMode() == 2 && runtime.samePattern(command, "sau:vterm "))
            {
                runtime.setRuntimeAuxiliary(user, std::strtol(requestBuffer + 0x2d, nullptr, 10));
                runtime.setRuntimeState(user, 3);
                runtime.restoreMessageBlock();
                return;
            }

            ensure_remote_user_entered(user, runtime, listState, runtime);
            if (runtime.sameText(command, "sau:scan"))
            {
                runtime.displayScanOfUsers(false);
                runtime.sendReadResponse(requestBuffer, sizeof(PlayerRecord), runtime.get_player(user), 0);
            }
            if (runtime.sameText(command, "sau:muduser"))
            {
                if (auto *player = runtime.get_player(user))
                {
                    runtime.sendReadResponse(requestBuffer, sizeof(PlayerRecord), player, 0);
                    runtime.restoreMessageBlock();
                    return;
                }
            }
        }
        runtime.restoreMessageBlock();
        runtime.rejectRequest();
    }

} // namespace wccmmud
