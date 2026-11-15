#include "lifecycle_command_runtime.hpp"

#include "command_input.hpp"
#include "character_methods.hpp"
#include "following_methods.hpp"
#include "gang_methods.hpp"
#include "native_dependency.hpp"
#include "spell_output_runtime.hpp"
#include "party_methods.hpp"
#include "room_command_runtime.hpp"
#include "suicide_command_methods.hpp"
#include "support_methods.hpp"
#include "monster_runtime.hpp"
#include "related_methods.hpp"
#include "persistent_info.hpp"
#include "stored_player_table.hpp"
#include "quarter4_command_runtime.hpp"
#include "native_command_trace.hpp"
#include "main_menu_runtime.hpp"

namespace wccmmud::runtime
{
    namespace
    {
        class LifecycleCommandAdapter final : public SuicideCommandRuntime,
                                              public KillUserRuntime,
                                              public FollowingRuntime,
                                              public DynamicPlayerStats,
                                              public EvilPointSaveRuntime,
                                              public PermanentSaveRuntime,
                                              public InputMatcher
        {
            public:
                LifecycleCommandAdapter(WorldRuntime &world, const std::string &line, RandomSource &random,
                                        PlayerCommandHost &host, int user, std::string *sharedOutput = nullptr)
                    : world_(world), input_(line), random_(random), host_(host), user_(user),
                      buffer_(sharedOutput ? *sharedOutput : localBuffer_),
                      actionTrace_([this](std::string_view text) { append(text); },
                                   [this](int user) { tell_user(user); }),
                      playerTable_(world, host)
                {
                    committing().bindTextBlockBuffers(world_.textBuffers);
                    static_cast<KillUserRuntime &>(*this).bindTextBlockBuffers(world_.textBuffers);
                    settings_.normalStartRoom = world_.deathSettings.normalStartRoom;
                    settings_.evilStartRoom = world_.deathSettings.evilStartRoom;
                    settings_.preserveExperienceOnReroll = world_.deathSettings.preserveExperienceOnReroll;
                }

                SuicideCommandRuntime &committing()
                {
                    return *this;
                }

                int currentUser() const override
                {
                    return user_;
                }

                int terminalCount() const override
                {
                    return static_cast<int>(host_.peers.size());
                }

                PlayerRecord *get_player(int user) override
                {
                    return lookupNativePlayerSlot(host_, user,
                                                  [this](std::string_view text, int recipient)
                                                  { world_.internal_error(text, recipient); });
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

                void append(std::string_view text) override
                {
                    buffer_.append(text);
                }

                void appendSpellTerminationText(std::string_view text) override
                {
                    append(text);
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

                int argumentCount() const override
                {
                    return input_.count();
                }

                const char *argument(std::size_t index) const override
                {
                    return input_.argument(index);
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                const ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return world_.content.get_item_data(number);
                }

                const SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    return world_.content.get_spell_data(number);
                }

                std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                                    std::uint32_t secondary, std::int32_t *value) override
                {
                    return wccmmud::get_user_ability_value(ability, user, player, secondary, value, committing(),
                                                           world_.content, world_.content, world_.content,
                                                           world_.content);
                }

                std::int16_t sameto(const char *first, const char *second) override
                {
                    return world_.sameto(first, second);
                }

                std::int16_t sameas(const char *first, const char *second) override
                {
                    return world_.sameas(first, second);
                }

                const char *skpwrd(const char *text) override
                {
                    return world_.skpwrd(text);
                }

                const char *skpwht(const char *text) override
                {
                    return world_.skpwht(text);
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int excluded, int secondExcluded, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    (void)broadcastQuarter4Room(world_, buffer_, map, room, excluded, secondExcluded, visibility, blind,
                                                prompt, colour, host_);
                    buffer_.clear();
                }

                std::uint8_t tournamentMode() const override
                {
                    return world_.settings.combatRoomPolicy;
                }

                bool blockSuicideInType5Rooms() const override
                {
                    return world_.deathSettings.arenaRescueEnabled;
                }

                ItemDisposalState &suicideItemDisposalState() override
                {
                    return disposal_;
                }

                const CommitSuicideSettings &suicideSettings() const override
                {
                    return settings_;
                }

                void setHostSubstate(int user, std::int32_t substate) override
                {
                    host_.peers.at(user).state->host.substateAt1C = substate;
                }

                void enableSecretEcho(char mask, std::size_t maximumLength) override
                {
                    auto &state = *host_.peers.at(currentUser()).state;
                    state.echo = false;
                    state.secretInputMask = mask;
                    state.secretInputMaximumLength = maximumLength;
                }

                void echonu(int user) override
                {
                    auto &state = *host_.peers.at(user).state;
                    state.echo = true;
                    state.secretInputMask = '\0';
                    state.secretInputMaximumLength = 0;
                }

                void prfPrompt(int user) override
                {
                    append(host_.prompt(user));
                }

                void tellUser(int user) override
                {
                    tell_user(user);
                }

                void removeFromGroup(int user) override
                {
                    remove_from_group(user, committing(), static_cast<FollowingRuntime &>(*this));
                }

                void stopDraggingUser(int user) override
                {
                    stop_dragging_user(user, committing(), static_cast<FollowingRuntime &>(*this));
                }

                void stopFollowing(int leader, int follower) override
                {
                    stop_following(leader, follower, *this);
                }

                void killAutocombatAgainst(int user) override
                {
                    if (host_.autocombat)
                    {
                        kill_autocombat_against(user, *host_.autocombat, committing(),
                                                static_cast<FollowingRuntime &>(*this));
                        syncCombat();
                    }
                    else
                    {
                        requireIdleCombat();
                    }
                }

                void killAutocombat(int user, bool clampEnergy) override
                {
                    if (host_.autocombat)
                    {
                        kill_autocombat(user, clampEnergy, *host_.autocombat, committing());
                        syncCombat();
                    }
                    else
                    {
                        requireIdleCombat();
                        // An empty known-idle queue still performs the native clamp.
                        AutocombatState idle(host_.peers.size());
                        kill_autocombat(user, clampEnergy, idle, committing());
                    }
                }

                void clearGangInvitations(int user, int) override
                {
                    if (!host_.gangInvitations)
                    {
                        throw NativeDependencyError("Suicide cleanup requires the shared native gang-invitation list");
                    }
                    clear_gang_invitations(user, nullptr, *host_.gangInvitations, committing());
                }

                void dismissUsersAngels(int user) override
                {
                    dismissWorldUserAngels(world_, user, host_);
                }

                void cleanupPendingCommands(int user) override
                {
                    auto &pending = host_.peers.at(user).state->pending;
                    pending.heads.resize(host_.peers.size(), nullptr);
                    cleanup_pending_commands(user, pending);
                }

                bool itemOwnerLoggingEnabled() const override
                {
                    return world_.trackLimitedItemOwners();
                }

                void logItemOwner(std::string_view line) override
                {
                    world_.logLimitedItemOwner(line);
                }

                int addItemToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden,
                                  std::int32_t uses) override
                {
                    return add_item_to_room(room, map, item, hidden, uses, committing(), world_.content, world_,
                                            committing());
                }

                bool itemDropDiagnosticsEnabled() const override
                {
                    return false;
                }

                void saveEvilPoints(int user) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Final-life suicide requires the local generic record store");
                    }
                    save_evil_points(user, *host_.store, *this);
                }

                std::uint16_t today() override
                {
                    if (!host_.today)
                    {
                        throw NativeDependencyError("Final-life suicide requires the host packed date");
                    }
                    return host_.today();
                }

                std::int32_t evilPointRetentionPercent() const override
                {
                    return world_.settings.evilPointRetentionPercent;
                }

                const ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return world_.content.get_class_data(number);
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return world_.content.get_race_data(number);
                }

                std::string_view currentUserAlias(int user) const override
                {
                    if (user < 0 || user >= terminalCount())
                    {
                        return {};
                    }
                    const auto &peer = host_.peers[user];
                    if (peer.state)
                    {
                        return peer.state->userAlias;
                    }
                    return peer.player ? std::string_view(peer.player->bbsName) : std::string_view{};
                }

                std::uint8_t currentUserDailyValue(int user) const override
                {
                    return user >= 0 && user < terminalCount() && host_.peers[user].state
                               ? host_.peers[user].state->userDailyValue
                               : 0;
                }

                void savePermanentInfo(int user, bool includeExperience) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Reroll requires the local generic record store");
                    }
                    save_permanent_info(user, includeExperience, *host_.store, *this);
                }

                void removeReroll(int user) override
                {
                    if (!host_.rankings)
                    {
                        throw NativeDependencyError("Reroll requires the native top-list cache");
                    }
                    (void)remove_reroll(user, *host_.rankings, committing());
                }

                void removeFromGang(int user, const char *gangName) override
                {
                    if (!host_.gangInvitations)
                    {
                        throw NativeDependencyError("Reroll requires the native gang-invitation cache");
                    }
                    (void)remove_from_gang(user, gangName, committing(), world_.gangs, *host_.gangInvitations, *this,
                                           committing());
                }

                void removeUsersBankbooks(int user) override
                {
                    const auto *player = get_player(user);
                    if (player)
                    {
                        world_.bankbooks.delete_users_bankbooks(player->bbsName);
                    }
                }

                void leaveFullscreenHostMode(int) override
                {
                    // The local TCP host does not enter WG fullscreen mode. The original
                    // call is made after clear_player, where its player gate also fails.
                }

                void prfMenu(int user) override
                {
                    playerCleared_ = true;
                    host_.peers.at(user).state->finalReroll = true;
                    displaySharedMainMenu(world_, user, host_, buffer_);
                }

                std::int32_t mudLogMode() const override
                {
                    return world_.ini.sysLogDeaths;
                }

                void mudLog(std::string_view line) override
                {
                    world_.mudLog(line);
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t second) override
                {
                    return random_.genrdn(first, second);
                }

                void update_dynamic_stats(PlayerRecord *player) override
                {
                    wccmmud::update_dynamic_stats(player, world_.content, world_.content, world_.content,
                                                  world_.content);
                }

                void calculateSecondaryStats(int user, std::uint8_t mode) override
                {
                    calculate_secondary_stats(user, mode, committing(), world_.content, world_.content, world_.content,
                                              world_.content, *this);
                }

                void knockPlayerDown(PlayerRecord &player) override
                {
                    knock_player_down(-1, &player, committing(), committing());
                }

                std::int32_t pickValidRandomDirection(std::uint32_t map, std::uint32_t room) override
                {
                    return pick_valid_random_direction(map, room, world_, random_);
                }

                void moveUser(int user, std::uint32_t direction, std::int32_t mode) override
                {
                    flush();
                    moveRoomUser(world_, user, static_cast<std::int32_t>(direction), mode, random_, host_);
                }

                void moveMonster(std::uint32_t monster, std::int32_t direction, int user, bool follower) override
                {
                    moveWorldMonster(world_, monster, direction, user, follower, random_, host_, buffer_);
                }

                void displaySpellTermination(int user, const SpellRecord &spell, std::uint32_t number) override
                {
                    emitSpellTermination(user, spell, number, world_.messages, *this);
                }

                void castNoTargetSpellCopy(std::uint16_t spell, int user, std::uint8_t mode) override
                {
                    (void)castSharedUpkeepSpellCopy(world_, user, spell, mode, random_, host_, buffer_);
                }

                bool seekAtOrAfter(std::uint32_t number, std::uint16_t part, TextBlockRecord &target) override
                {
                    return world_.content.seekAtOrAfter(number, part, target);
                }

                std::uint8_t performMatchedAction(int user, std::string actions) override
                {
                    return performMatchedActionBuffer(user, actions.data());
                }

                std::uint8_t performMatchedActionBuffer(int user, char *actions) override
                {
                    return performRoomMatchedActionBuffer(world_, user, actions, random_, host_, buffer_, *this);
                }

                CommandTrace *textActionTrace(int user) override
                {
                    return host_.peers.at(user).state->access.diagnosticAt00 != 0 ? &actionTrace_ : nullptr;
                }

                void reset() override
                {
                    input_.restore();
                }

                bool matches(std::string_view pattern) override
                {
                    const std::string terminated(pattern);
                    return wildcard_match(terminated.c_str(), input_.input());
                }

                void invalidPlayerIndex(int, int) override
                {
                    throw NativeDependencyError("Suicide received an invalid native terminal slot");
                }

                void showConstant(std::string_view title, std::string_view text) override
                {
                    world_.shocst(title, text);
                }

                void dfaSetBlk(RecordTable table) override
                {
                    playerTable_.dfaSetBlk(table);
                }

                void dfaRstBlk() override
                {
                    playerTable_.dfaRstBlk();
                }

                bool dfaQuery(const void *key, std::size_t bytes, int number, int operation) override
                {
                    return playerTable_.dfaQuery(key, bytes, number, operation);
                }

                bool dfaQueryNextPosition(int operation) override
                {
                    return playerTable_.dfaQueryNextPosition(operation);
                }

                bool dfaStepLock(void *record, std::size_t bytes, int operation, int lock) override
                {
                    return playerTable_.dfaStepLock(record, bytes, operation, lock);
                }

                bool dfaAcqLock(void *record, std::size_t bytes, const void *key, std::size_t keyBytes, int number,
                                int operation, int lock) override
                {
                    return playerTable_.dfaAcqLock(record, bytes, key, keyBytes, number, operation, lock);
                }

                std::uint32_t dfaAbs() override
                {
                    return playerTable_.dfaAbs();
                }

                bool dfaAcqAbsLock(void *record, std::size_t bytes, std::uint32_t position, int key, int lock) override
                {
                    return playerTable_.dfaAcqAbsLock(record, bytes, position, key, lock);
                }

                void dfaGetAbsLock(void *record, std::uint32_t position, int key, int lock) override
                {
                    playerTable_.dfaGetAbsLock(record, position, key, lock);
                }

                bool dfaUpdateDup(const void *record, std::size_t bytes) override
                {
                    return playerTable_.dfaUpdateDup(record, bytes);
                }

                bool dfaInsertDup(const void *record, std::size_t bytes) override
                {
                    return playerTable_.dfaInsertDup(record, bytes);
                }

                bool dfaInsertVariable(const void *record, std::size_t bytes) override
                {
                    return playerTable_.dfaInsertVariable(record, bytes);
                }

                void dfaDelete() override
                {
                    playerTable_.dfaDelete();
                }

                void internal_error(std::string_view message, int user) override
                {
                    world_.internal_error(message, user);
                }

                void shocst(std::string_view title, std::string_view message) override
                {
                    world_.shocst(title, message);
                }

                void savePlayer(int user) override
                {
                    save_player(user, committing(), playerTable_, committing());
                }

                void resetMessageBank() override
                {
                    // The standalone callback owns one game-message bank for its duration.
                }

                bool playerCleared() const
                {
                    return playerCleared_;
                }

                std::uint32_t checkDeath(PlayerRecord *suppliedPlayer = nullptr)
                {
                    return check_kill_user(suppliedPlayer, currentUser(), disposal_, world_.deathSettings,
                                           static_cast<KillUserRuntime &>(*this));
                }

                std::uint32_t command(PlayerRecord &player, int code)
                {
                    if (code != 0x2c && code != 0x31)
                    {
                        throw NativeDependencyError("Unknown native lifecycle command binding");
                    }
                    return cmd_suicide(player, code, committing(), committing(), committing());
                }

                std::uint32_t commit()
                {
                    return commit_suicide(currentUser(), disposal_, settings_, committing());
                }

            private:
                void requireIdleCombat()
                {
                    for (const auto &peer : host_.peers)
                    {
                        if (peer.fighting && *peer.fighting)
                        {
                            throw NativeDependencyError("Suicide cleanup requires the shared native autocombat queue");
                        }
                    }
                }

                void syncCombat()
                {
                    for (int user = 0; user < terminalCount(); ++user)
                    {
                        if (host_.peers[user].fighting)
                        {
                            *host_.peers[user].fighting = is_inside_autocombat(user, *host_.autocombat);
                        }
                    }
                }

                WorldRuntime &world_;
                CommandInput input_;
                RandomSource &random_;
                PlayerCommandHost &host_;
                int user_;
                CommitSuicideSettings settings_;
                ItemDisposalState disposal_;
                bool playerCleared_ = false;
                std::string localBuffer_;
                std::string &buffer_;
                HostCommandTrace actionTrace_;
                StoredPlayerTable playerTable_;
        };
    } // namespace

    std::uint32_t handleLifecycleCommand(WorldRuntime &world, PlayerRecord &player, int code, const std::string &line,
                                         RandomSource &random, PlayerCommandHost &host)
    {
        LifecycleCommandAdapter adapter(world, line, random, host, host.currentUser);
        try
        {
            const auto result = adapter.command(player, code);
            adapter.flush();
            return result;
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
    }

    std::uint32_t commitLifecycleSuicide(WorldRuntime &world, int user, RandomSource &random, PlayerCommandHost &host)
    {
        LifecycleCommandAdapter adapter(world, {}, random, host, user);
        try
        {
            const auto result = adapter.commit();
            adapter.flush();
            return result;
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
    }

    std::uint32_t checkLifecycleDeath(WorldRuntime &world, int user, RandomSource &random, PlayerCommandHost &host)
    {
        LifecycleCommandAdapter adapter(world, {}, random, host, user);
        try
        {
            const auto result = adapter.checkDeath();
            adapter.flush();
            return result;
        }
        catch (...)
        {
            adapter.flush();
            throw;
        }
    }

    LifecycleDeathOutcome resolveSharedLifecycleDeath(WorldRuntime &world, PlayerRecord *suppliedPlayer, int user,
                                                      RandomSource &random, PlayerCommandHost &host,
                                                      std::string &pendingOutput)
    {
        LifecycleCommandAdapter adapter(world, {}, random, host, user, &pendingOutput);
        const auto result = adapter.checkDeath(suppliedPlayer);
        // No extra send: a healthy/nonlethal check leaves the caller's PRF intact.
        return {result, adapter.playerCleared()};
    }

    std::unique_ptr<UserLeaveRuntime> makeUserLeaveServices(WorldRuntime &world, RandomSource &random,
                                                            PlayerCommandHost &host, int user, std::string &output)
    {
        auto services = std::make_unique<LifecycleCommandAdapter>(world, std::string{}, random, host, user, &output);
        // Select the existing suicide/leave base, rather than the second death base.
        return std::unique_ptr<UserLeaveRuntime>(static_cast<SuicideCommandRuntime *>(services.release()));
    }

    void cleanupSharedUser(WorldRuntime &world, int user, RandomSource &random, PlayerCommandHost &host)
    {
        LifecycleCommandAdapter adapter(world, {}, random, host, user);
        try
        {
            cleanup_when_user_leaves(user, adapter.committing(), adapter.committing());
            adapter.flush();
        }
        catch (...)
        {
            adapter.flush();
            throw;
        }
    }
} // namespace wccmmud::runtime
