#include "existing_stat_editor_runtime.hpp"

#include "active_user_methods.hpp"
#include "character_stat_editor.hpp"
#include "fullscreen_host_methods.hpp"
#include "main_command_parser.hpp"
#include "native_dependency.hpp"
#include "status_runtime.hpp"

#include <algorithm>
#include <cctype>

namespace wccmmud::runtime
{
    namespace
    {
        class ExistingStatDoneAdapter final : public CharacterStatDoneRuntime,
                                              public FullscreenHostRuntime,
                                              public GameSessions,
                                              public DynamicPlayerStats
        {
            public:
                ExistingStatDoneAdapter(WorldRuntime &world, const ExistingStatForm &form, RandomSource &random,
                                        PlayerCommandHost &host)
                    : world_(world), form_(form), random_(random), host_(host)
                {
                    for (std::size_t index = 0; index < statText_.size(); ++index)
                    {
                        statText_[index] = std::to_string(form_.stats[index]);
                    }
                }

                CharacterStatDoneRuntime &done()
                {
                    return *this;
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                int terminalCount() const override
                {
                    return static_cast<int>(host_.peers.size());
                }

                PlayerRecord *get_player(int user) override
                {
                    return user >= 0 && user < terminalCount() ? host_.peers[user].player : nullptr;
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return world_.content.get_race_data(number);
                }

                HostUserView usroff(int user) override
                {
                    return user >= 0 && user < terminalCount() && host_.peers[user].state
                               ? HostUserView{static_cast<std::uint8_t>(host_.peers[user].state->host.flagsAt00 >> 16),
                                              1, host_.peers[user].state->host.substateAt1C}
                               : HostUserView{};
                }

                std::int32_t gameModule() const override
                {
                    return 1;
                }

                std::uint8_t runtimeState(int user) const override
                {
                    return user >= 0 && user < terminalCount() && host_.peers[user].state
                               ? host_.peers[user].state->access.runtimeStateAt0C
                               : 0;
                }

                bool isActiveGameUser(int user) override
                {
                    return is_active_game_user(user, *this);
                }

                int maximumConcurrentGameUsers() const override
                {
                    if (host_.maximumConcurrentGameUsers <= 0)
                    {
                        throw NativeDependencyError(
                            "Stat editor completion requires the configured native concurrent-user limit");
                    }
                    return host_.maximumConcurrentGameUsers;
                }

                void append(std::string_view text) override
                {
                    buffer_.append(text);
                }

                void tell_user(int user) override
                {
                    host_.emit(user, buffer_);
                    buffer_.clear();
                }

                void clrprf() override
                {
                    buffer_.clear();
                }

                void flush()
                {
                    if (!buffer_.empty())
                    {
                        tell_user(currentUser());
                    }
                }

                bool hostControlMarkersEnabled() const override
                {
                    return false;
                }

                void selectGameMessageBank() override
                {
                } // Native completion emits recovered literal text.

                void resetMessageBank() override
                {
                }

                void switchHostTerminal(int, int) override
                {
                } // Single local game owns the terminal.

                void setHostModuleToGame(int) override
                {
                } // The local host has only module 1.

                void setHostSubstate(int user, std::uint32_t substate) override
                {
                    host_.peers.at(user).state->host.substateAt1C = static_cast<std::int32_t>(substate);
                }

                std::uint32_t hostSubstate(int user) const override
                {
                    return static_cast<std::uint32_t>(host_.peers.at(user).state->host.substateAt1C);
                }

                const char *formFieldText(int field) override
                {
                    // Native FSD fields use STR, INT, WILL, AGIL, HEALTH, CHARM order.
                    switch (field)
                    {
                    case 0:
                        return get_player(currentUser())->characterName.first;
                    case 1:
                        return form_.familyName.c_str();
                    case 6:
                        return statText_[2].c_str();
                    case 9:
                        return statText_[0].c_str();
                    case 12:
                        return statText_[1].c_str();
                    case 15:
                        return statText_[4].c_str();
                    case 18:
                        return statText_[3].c_str();
                    case 21:
                        return statText_[5].c_str();
                    default:
                        throw NativeDependencyError("Existing stat form requested an unbound native FSD field");
                    }
                }

                std::uint8_t formFieldOrdinal(int field) override
                {
                    switch (field)
                    {
                    case 22:
                        return form_.hairLength;
                    case 23:
                        return form_.hairColor;
                    case 24:
                        return form_.eyeColor;
                    default:
                        throw NativeDependencyError("Existing stat form requested an unbound appearance ordinal");
                    }
                }

                bool editingExistingCharacter() const override
                {
                    return true;
                }

                bool blankLastNameAllowed() const override
                {
                    return host_.blankLastNameAllowed;
                }

                const char *skipWhitespace(const char *text) override
                {
                    return world_.skpwht(text);
                }

                void removeWhitespace(char *text) override
                {
                    char *write = text;
                    for (char *read = text; *read; ++read)
                    {
                        if (!std::isspace(static_cast<unsigned char>(*read)))
                        {
                            *write++ = *read;
                        }
                    }
                    *write = '\0';
                }

                std::uint32_t parseCommand(std::int32_t &command, const char *text) override
                {
                    std::string padded(text);
                    padded.resize(std::max<std::size_t>(16, padded.size() + 1), '\0');
                    return parse_command(command, padded.c_str());
                }

                void clearPlayer(int) override
                {
                    throw NativeDependencyError(
                        "Rejected existing stat form requires the native WG clear-player lifecycle");
                }

                void showMenu(int) override
                {
                    throw NativeDependencyError("Stat editor menu return requires the original MajorMUD menu catalog");
                }

                bool hasPersistentCharacterKey() override
                {
                    return host_.persistentCharacterKey;
                }

                void update_dynamic_stats(PlayerRecord *player) override
                {
                    wccmmud::update_dynamic_stats(player, world_.content, world_.content, world_.content,
                                                  world_.content);
                }

                void calculateSecondaryStats(int user, std::uint8_t mode) override
                {
                    calculate_secondary_stats(user, mode, done(), world_.content, world_.content, world_.content,
                                              world_.content, *this);
                }

                void savePlayer(int user) override
                {
                    host_.save(user);
                }

                void showStatus(int user) override
                {
                    auto *player = get_player(user);
                    NativeStatusView backing(*player);
                    append(renderStatusRaw(world_.data, backing.view(), player));
                    tell_user(user);
                }

                bool hostUserIsHidden(int user) const override
                {
                    // Original ljndun: usroff(user)->byte +1 mask 0x40 (IDA 4544/4626).
                    return (host_.peers.at(user).state->host.flagsAt00 & 0x4000u) != 0;
                }

                void tellGame(int excluded, std::int32_t, std::uint8_t, std::uint8_t) override
                {
                    for (int user = 0; user < terminalCount(); ++user)
                    {
                        if (user != excluded && get_player(user) && isActiveGameUser(user))
                        {
                            host_.emit(user, buffer_);
                        }
                    }
                    buffer_.clear();
                }

                void enterFullscreenHostMode(int user) override
                {
                    enter_fullscreen_host_mode(user, *this);
                }

                FullscreenHostUserState &fullscreenState(int user) override
                {
                    return host_.peers.at(user).state->fullscreen;
                }

                void setTrigger(int, int) override
                {
                } // No WG terminal-trigger service is installed.

                void closeUser(int) override
                {
                } // This is the optional FSD control layer, not TCP logout.

                void transmitBufferedExact(int user) override
                {
                    host_.transmitExact(user, std::string_view(buffer_.c_str()));
                }

                void transmitBuffered(int user) override
                {
                    host_.transmitBbs(user, buffer_);
                }

                void transmit(int user, std::string_view text) override
                {
                    host_.transmitBbs(user, text);
                }

                void transmitExact(int user, std::string_view text) override
                {
                    host_.transmitExact(user, text);
                }

                void rewindOutput() override
                {
                    clrprf();
                }

                std::uint16_t today() override
                {
                    if (!host_.today)
                    {
                        throw NativeDependencyError("Stat editor date update requires the imported WG today encoding");
                    }
                    return host_.today();
                }

                void appendPrompt(int user) override
                {
                    append(host_.prompt(user));
                }

                void restoreHostInputFunction(int user) override
                {
                    // btuxnf(user,0,0x13) restores ordinary line input. The standalone
                    // transport already supplies line events after its local form closes.
                    auto &state = *host_.peers.at(user).state;
                    state.echo = true;
                    state.secretInputMask = '\0';
                    state.secretInputMaximumLength = 0;
                }

                void beginNameValidationPolling(int) override
                {
                    throw NativeDependencyError("Existing stat completion reached native asynchronous name validation");
                }

                void beginGameUserPolling(int user) override
                {
                    host_.peers.at(user).state->host.pollingCallbackAt48 = 1;
                }

                void rebuildActiveUserList() override
                {
                    rebuild_active_user_order(*this, done(), host_.activeUsers ? *host_.activeUsers : userOrder_);
                }

                void internalError(std::string_view message, std::int32_t user) override
                {
                    world_.internal_error(message, user);
                }

            private:
                WorldRuntime &world_;
                const ExistingStatForm &form_;
                RandomSource &random_; // Reserved for secondary-stat host services.
                PlayerCommandHost &host_;
                std::array<std::string, 6> statText_;
                ActiveUserListState userOrder_;
                std::string buffer_;
        };
    } // namespace

    void finishExistingStatEditor(WorldRuntime &world, PlayerRecord &player, const ExistingStatForm &form, bool save,
                                  RandomSource &random, PlayerCommandHost &host)
    {
        if (host.currentUser < 0 || static_cast<std::size_t>(host.currentUser) >= host.peers.size() ||
            host.peers[host.currentUser].player != &player)
        {
            throw NativeDependencyError("Existing stat form requires the current stable player slot");
        }
        if (save && form.familyName.size() > 18)
        {
            throw NativeDependencyError("Existing stat family field exceeds the native FSD maximum length");
        }
        if (!host.nameValidation)
        {
            throw NativeDependencyError("Stat editor completion requires shared native capacity-report state");
        }
        ExistingStatDoneAdapter adapter(world, form, random, host);
        try
        {
            finish_character_stat_editor(save ? 1 : 0, *host.nameValidation, adapter);
            adapter.flush();
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
    }
} // namespace wccmmud::runtime
