#include "background_runtime.hpp"
#include "autoplay_runtime.hpp"
#include "credit_methods.hpp"
#include "monster_runtime.hpp"
#include "native_dependency.hpp"
#include "player_command_runtime.hpp"

namespace wccmmud::runtime
{
    namespace
    {
        [[noreturn]] void unavailable(const char *service)
        {
            throw NativeDependencyError(service);
        }

        class BackgroundAdapter final : public InactivityRuntime, public PlayerRecords
        {
            public:
                BackgroundAdapter(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                  BackgroundHostState &state, BackgroundHostServices &services, std::string &output)
                    : world_(world), random_(random), host_(host), state_(state), services_(services), output_(output),
                      monsters_(makeWorldMonsterUpdateRuntime(world, random, host, output))
                {
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                void curusr(int user) override
                {
                    // Loaded WG curusr(-1) leaves usrnum unchanged; native scans still
                    // issue the restore call when the saved value is this sentinel.
                    if (user != -1)
                    {
                        host_.currentUser = user;
                    }
                }

                int terminalCount() const override
                {
                    return static_cast<int>(host_.peers.size());
                }

                HostUserView usroff(int user) override
                {
                    const auto *state = userState(user);
                    // flagsAt02 is the third byte of the host flags DWORD. Module ownership
                    // here is the standalone host's peer membership, as in command adapters.
                    return state ? HostUserView{static_cast<std::uint8_t>(state->host.flagsAt00 >> 16), 1,
                                                state->host.substateAt1C}
                                 : HostUserView{};
                }

                std::int32_t gameModule() const override
                {
                    return 1;
                }

                std::uint8_t runtimeState(int user) const override
                {
                    const auto *state = userState(user);
                    return state ? state->access.runtimeStateAt0C : 0;
                }

                PlayerRecord *get_player(int user) override
                {
                    return lookupNativePlayerSlot(host_, user,
                                                  [this](std::string_view text, int recipient)
                                                  { world_.internal_error(text, recipient); });
                }

                void deduct_exempt_credits(int user) override
                {
                    if (world_.settings.bypassPlayCredits)
                    {
                        return;
                    }
                    CreditGate credits(*this);
                    wccmmud::deduct_exempt_credits(user, credits);
                }

                void slow_update_character(int user) override
                {
                    character(user, false, true);
                }

                void medium_update_character(int user) override
                {
                    character(user, true, false);
                }

                void fast_update_character(int user) override
                {
                    // Native fast_update_characters has already established usrnum. A nested
                    // operation can change it; do not copy it back from a saved host value.
                    tickSharedPlayerCommands(world_, random_, host_, output_);
                    if (services_.characterResult)
                    {
                        services_.characterResult(user, 0);
                    }
                }

                void slow_update_monster(MonsterRecord &monster) override
                {
                    monsters_->slow_update_monster(monster);
                }

                void medium_update_monster(MonsterRecord &monster) override
                {
                    monsters_->medium_update_monster(monster);
                }

                void fast_update_monster(MonsterRecord &monster) override
                {
                    monsters_->fast_update_monster(monster);
                }

                void checkpointPhase(int phase) override
                {
                    if (services_.phase)
                    {
                        services_.phase(phase);
                    }
                }

                void emulate_users() override
                {
                    tickWorldAutoplay(world_, random_, host_, output_);
                }

                void save_characters() override
                {
                    Saves saves(*this);
                    // reload__wccmmud's option 15h is a live DWORD. save_characters
                    // rereads it after nested save callbacks instead of taking a snapshot.
                    wccmmud::save_characters(state_.characters, world_.settings.characterSavesPerCycle, saves);
                }

                void save_next_buffer() override
                {
                    world_.saveNextBuffer();
                }

                void rtkick(std::int32_t delay, KickCallback callback) override
                {
                    if (!services_.hostKick)
                    {
                        unavailable("Background callback requires WG rtkick");
                    }
                    services_.hostKick(delay, callback);
                }

                std::uint32_t sessionFlags(int user) const override
                {
                    return host_.peers.at(user).state->scratch.flagsAt00;
                }

                void addSessionFlags(int user, std::uint32_t flags) override
                {
                    host_.peers.at(user).state->scratch.flagsAt00 |= flags;
                }

                std::uint8_t inactivityMarker(int user) const override
                {
                    return host_.peers.at(user).state->access.sysopAt01;
                }

                void setCurrentSubstateIfAvailable(std::int32_t value) override
                {
                    if (auto *state = userState(currentUser()))
                    {
                        state->host.substateAt1C = value;
                    }
                }

                void setMessageBank() override
                {
                    if (!services_.messageBank)
                    {
                        unavailable("Inactivity callback requires the game message bank");
                    }
                    services_.messageBank(true);
                }

                void resetMessageBank() override
                {
                    services_.messageBank(false);
                }

                void byeNow(std::uint32_t reason) override
                {
                    if (!services_.byeNow)
                    {
                        unavailable("Inactivity callback requires WG byenow");
                    }
                    services_.byeNow(currentUser(), reason, output_);
                }

                void rebuildUserIndex() override
                {
                    rebuild_active_user_order(*this, *this, state_.users);
                }

            private:
                PlayerCommandState *userState(int user) const
                {
                    return user >= 0 && user < terminalCount() ? host_.peers[user].state : nullptr;
                }

                void savePlayer(int user)
                {
                    if (!host_.save)
                    {
                        unavailable("Background character save requires player persistence");
                    }
                    host_.save(user);
                }

                void character(int user, bool medium, bool slow)
                {
                    const auto &peer = host_.peers.at(user);
                    if (!peer.player || !peer.fighting)
                    {
                        unavailable("Background character tick requires its native player record");
                    }
                    const int result = world_.tickCharacter(*peer.player, random_, *peer.fighting, medium, slow,
                                                            world_.background.characters.mediumToggle, host_, output_);
                    if (services_.characterResult)
                    {
                        services_.characterResult(user, result);
                    }
                    else if (result)
                    {
                        unavailable("Character tick requires host death completion");
                    }
                }

                class Saves final : public CharacterSaveRuntime
                {
                    public:
                        explicit Saves(BackgroundAdapter &owner) : owner_(owner)
                        {
                        }

                        int terminalCount() const override
                        {
                            return owner_.terminalCount();
                        }

                        HostUserView usroff(int user) override
                        {
                            return owner_.usroff(user);
                        }

                        std::int32_t gameModule() const override
                        {
                            return owner_.gameModule();
                        }

                        std::uint8_t runtimeState(int user) const override
                        {
                            return owner_.runtimeState(user);
                        }

                        void savePlayer(int user) override
                        {
                            owner_.savePlayer(user);
                        }

                    private:
                        BackgroundAdapter &owner_;
                };

                // The standalone server has no WG account credit ledger or key evaluator.
                // Execute the recovered lookup/free-time gates, including charge==0 reads;
                // leave paid/expiration services explicit until the host supplies them.
                class CreditGate final : public ExemptCreditRuntime
                {
                    public:
                        explicit CreditGate(BackgroundAdapter &owner) : owner_(owner)
                        {
                        }

                        int currentUser() const override
                        {
                            return owner_.currentUser();
                        }

                        PlayerRecord *get_player(int user) override
                        {
                            return owner_.get_player(user);
                        }

                        bool isPresentGameUser(int user) const override
                        {
                            return is_present_game_user(user, owner_);
                        }

                        bool isActiveGameUser(int user) const override
                        {
                            return is_active_game_user(user, owner_);
                        }

                        bool loadStoredPlayerForCredits(int user, PlayerRecord &player) override
                        {
                            if (!owner_.host_.store)
                            {
                                unavailable("Credit lookup requires stored player records");
                            }
                            const auto &account = owner_.host_.peers.at(user).account;
                            if (account.empty())
                            {
                                unavailable("Credit lookup requires the host account identity");
                            }
                            const auto *stored = owner_.host_.store->find(account);
                            if (!stored)
                            {
                                return false;
                            }
                            player = *stored;
                            return true;
                        }

                        std::int32_t exemptCreditCharge() const override
                        {
                            return owner_.world_.sysop.exemptCredits;
                        }

                        std::int32_t freeExemptMinutes() const override
                        {
                            return owner_.world_.sysop.exemptFreeTime;
                        }

                        bool hasCreditExemptionKey() const override
                        {
                            unavailable("WG exemption key evaluation is unbound");
                        }

                        bool hasOperatorCreditKey() const override
                        {
                            unavailable("WG operator credit key evaluation is unbound");
                        }

                        bool deductCredits(int, std::int32_t, bool, bool) override
                        {
                            unavailable("WG account credit ledger is unbound");
                        }

                        void savePlayer(int user) override
                        {
                            owner_.savePlayer(user);
                        }

                        void exitFullscreen(int) override
                        {
                            unavailable("Credit expiration fullscreen cleanup is unbound");
                        }

                        void handleExpiredInactiveUser(int, int, const char *) override
                        {
                            unavailable("Credit expiration menu input is unbound");
                        }

                        void stopPolling(int user) override
                        {
                            owner_.host_.peers.at(user).state->host.pollingCallbackAt48 = 0;
                        }

                        void scheduleCreditDisconnect(int) override
                        {
                            unavailable("Credit expiration host state transition is unbound");
                        }

                        bool departureAnnouncementSuppressed(int) const override
                        {
                            unavailable("Credit departure flag binding is unbound");
                        }

                        void tellGame(int) override
                        {
                            unavailable("Credit departure broadcast is unbound");
                        }

                        void rebuildActiveUserList() override
                        {
                            owner_.rebuildUserIndex();
                        }

                        void append(std::string_view text) override
                        {
                            owner_.output_.append(text);
                        }

                        void tell_user(int user) override
                        {
                            owner_.host_.emit(user, owner_.output_);
                            owner_.output_.clear();
                        }

                        void clrprf() override
                        {
                            owner_.output_.clear();
                        }

                    private:
                        BackgroundAdapter &owner_;
                };

                WorldRuntime &world_;
                RandomSource &random_;
                PlayerCommandHost &host_;
                BackgroundHostState &state_;
                BackgroundHostServices &services_;
                std::string &output_;
                std::unique_ptr<MonsterUpdateRuntime> monsters_;
        };
    } // namespace

    std::unique_ptr<InactivityRuntime> makeWorldBackgroundRuntime(WorldRuntime &world, RandomSource &random,
                                                                  PlayerCommandHost &host, BackgroundHostState &state,
                                                                  BackgroundHostServices &services,
                                                                  std::string &pendingOutput)
    {
        return std::make_unique<BackgroundAdapter>(world, random, host, state, services, pendingOutput);
    }
} // namespace wccmmud::runtime
