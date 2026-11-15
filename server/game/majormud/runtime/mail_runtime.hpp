#pragma once
#include "player_command_runtime.hpp"
#include "command_input.hpp"

namespace wccmmud::runtime
{
    // Bind the real adapter input, including parsin's embedded NULs. Callers without
    // an active command must supply their WG input context explicitly; no raw-line
    // substitute is invented for diagnostics fired by background work.
    class MailInputScope
    {
        public:
            MailInputScope(PlayerCommandHost &host, CommandInput &input) : host_(host), previous_(host.mailInput)
            {
                host.mailInput = &input;
            }

            ~MailInputScope()
            {
                host_.mailInput = previous_;
            }

            MailInputScope(const MailInputScope &) = delete;
            MailInputScope &operator=(const MailInputScope &) = delete;

        private:
            PlayerCommandHost &host_;
            CommandInput *previous_;
    };

    void sendNativeFeedback(WorldRuntime &, int user, char *input, PlayerCommandHost &);
    void reportNativeInternalError(WorldRuntime &, int user, const char *error, PlayerCommandHost &,
                                   std::string &output);
    // Native internal_error returns after reporting. Preserve that continuation
    // only when the original mutable WG input is bound for this host call.
    void reportNativeInternalErrorOrThrow(WorldRuntime &, int user, std::string_view error, PlayerCommandHost &,
                                          std::string &output);
    void updateNativeDiagnosticPhase(WorldRuntime &, int value, int user);
} // namespace wccmmud::runtime
