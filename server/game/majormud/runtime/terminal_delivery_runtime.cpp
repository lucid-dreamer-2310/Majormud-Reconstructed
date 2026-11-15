#include "terminal_delivery_runtime.hpp"
#include "player_command_runtime.hpp"
#include "tell_user.hpp"
#include "native_dependency.hpp"

namespace wccmmud::runtime
{
    namespace
    {
        using Sink = std::function<void(int, std::string_view)>;

        class TerminalDelivery final : public TellUserRuntime
        {
            public:
                TerminalDelivery(const std::vector<PlayerCommandPeer> &peers, const Sink &whole, const Sink &exact,
                                 std::string_view text)
                    : peers_(peers), whole_(whole), exact_(exact), text_(text.substr(0, text.find('\0')))
                {
                }

                std::string_view formattedBuffer() const override
                {
                    return text_;
                }

                void rewindFormattedBuffer() override
                {
                } // The emitting adapter owns prfptr.

                int terminalCount() const override
                {
                    return static_cast<int>(peers_.size());
                }

                HostUserView usroff(int user) override
                {
                    return {0, 1, peers_.at(user).state->host.substateAt1C};
                }

                std::int32_t gameModule() const override
                {
                    return 1;
                }

                std::uint8_t runtimeState(int) const override
                {
                    return 0;
                }

                PlayerRecord *get_player(int user) override
                {
                    return peers_.at(user).player;
                }

                void sendWholeBbsMessage(int user, std::string_view text) override
                {
                    whole_(user, text);
                }

                void sendBbsBytes(int user, std::string_view bytes) override
                {
                    exact_(user, bytes);
                }

                std::int32_t cursorAdjustment(int user) const override
                {
                    return static_cast<std::int32_t>(peers_.at(user).state->fullscreen.fieldAt54.get());
                }

                void setCursorAdjustment(int user, std::int32_t value) override
                {
                    peers_.at(user).state->fullscreen.fieldAt54 = static_cast<std::uint32_t>(value);
                }

                PreparedGameModuleText prepareGameModuleText(std::string_view) override
                {
                    remote();
                }

                std::string_view systemId() const override
                {
                    remote();
                }

                std::string_view accountName(int) const override
                {
                    remote();
                }

                void sendGameModulePacket(int, const GameModuleTextPacket &) override
                {
                    remote();
                }

                std::uint8_t connectionMode(int) const override
                {
                    remote();
                }

                int virtualTerminalMode() const override
                {
                    remote();
                }

                bool vtmsndok(int) const override
                {
                    remote();
                }

                int socketForUser(int) const override
                {
                    remote();
                }

                void sendVirtualTerminal(int, std::string_view) override
                {
                    remote();
                }

            private:
                [[noreturn]] static void remote()
                {
                    throw NativeDependencyError("Remote tell_user delivery requires WG packet/VT services");
                }

                const std::vector<PlayerCommandPeer> &peers_;
                const Sink &whole_;
                const Sink &exact_;
                std::string_view text_;
        };
    } // namespace

    void bindNativeTerminalDelivery(PlayerCommandHost &host)
    {
        if (!host.emitBbs || !host.emitExact)
        {
            throw NativeDependencyError("Native tell_user delivery requires both BBS transports");
        }
        host.emit = [peers = host.peers, whole = host.emitBbs, exact = host.emitExact](int user, std::string_view text)
        {
            // Retain the standalone host's empty-slot boundary, outside the DLL body.
            if (user < 0 || static_cast<std::size_t>(user) >= peers.size() || !peers[user].state)
            {
                return;
            }
            TerminalDelivery runtime(peers, whole, exact, text);
            wccmmud::tell_user(user, runtime);
        };
    }
} // namespace wccmmud::runtime
