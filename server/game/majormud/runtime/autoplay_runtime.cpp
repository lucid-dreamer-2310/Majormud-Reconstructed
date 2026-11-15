#include "autoplay_runtime.hpp"
#include "autoplay_methods.hpp"
#include "native_dependency.hpp"
#include "player_command_runtime.hpp"
#include "world_runtime.hpp"

namespace wccmmud::runtime
{
    namespace
    {
        class AutoplayAdapter final : public AutoplayRuntime, public GameSessions, public PlayerRecords
        {
            public:
                AutoplayAdapter(WorldRuntime &world, PlayerCommandHost &host, std::string &output)
                    : world_(world), host_(host), output_(output)
                {
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                int terminalCount() const override
                {
                    return static_cast<int>(host_.peers.size());
                }

                HostUserView usroff(int user) override
                {
                    return user >= 0 && user < terminalCount() && host_.peers[user].state
                               ? HostUserView{0, 1, host_.peers[user].state->host.substateAt1C}
                               : HostUserView{};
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
                    return lookupNativePlayerSlot(host_, user,
                                                  [this](std::string_view text, int recipient)
                                                  { world_.internal_error(text, recipient); });
                }

                std::string_view hostInput() const override
                {
                    return world_.hostInput.input();
                }

                void setHostInput(std::string_view command) override
                {
                    world_.hostInput.assignRaw(command);
                }

                void parseHostInput() override
                {
                    dispatchLine_.assign(world_.hostInput.input());
                    world_.hostInput.parse();
                }

                void selectCurrentUser(int user) override
                {
                    host_.currentUser = user;
                }

                void handleHostInput() override
                {
                    if (!host_.submitInput)
                    {
                        throw NativeDependencyError("AutoPlay requires ordinary host input dispatch");
                    }
                    host_.submitInput(currentUser(), dispatchLine_);
                }

                char sayPrefix() const override
                {
                    return static_cast<char>(world_.settings.talkCharacterByte);
                }

                char yellPrefix() const override
                {
                    return static_cast<char>(world_.settings.yellCharacterByte);
                }

                void append(std::string_view bytes) override
                {
                    output_.append(bytes);
                }

                void tell_user(int user) override
                {
                    host_.emit(user, output_);
                    output_.clear();
                }

                void clrprf() override
                {
                    output_.clear();
                }

                bool diagnosticDisplayEnabled() const override
                {
                    return false;
                }

                std::pair<int, int> cursorPosition() const override
                {
                    unavailableConsole();
                }

                void writeAt(int, int, std::string_view) override
                {
                    unavailableConsole();
                }

                void locate(int, int) override
                {
                    unavailableConsole();
                }

            private:
                [[noreturn]] static void unavailableConsole()
                {
                    throw NativeDependencyError("AutoPlay diagnostic display requires a host console");
                }

                WorldRuntime &world_;
                PlayerCommandHost &host_;
                std::string &output_;
                std::string dispatchLine_;
        };
    } // namespace

    void tickWorldAutoplay(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                           std::string &pendingOutput)
    {
        if (!host.autocombat)
        {
            throw NativeDependencyError("AutoPlay requires shared autocombat state");
        }
        AutoplayAdapter adapter(world, host, pendingOutput);
        try
        {
            tick_autoplay(world.emulation, world.diagnosticDisplay, adapter, world, world, adapter, *host.autocombat,
                          random, adapter);
        }
        catch (const AutoplayRoomFault &fault)
        {
            throw NativeDependencyError(fault.what());
        }
    }
} // namespace wccmmud::runtime
