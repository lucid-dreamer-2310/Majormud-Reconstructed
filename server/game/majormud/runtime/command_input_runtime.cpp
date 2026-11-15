#include "command_input_runtime.hpp"
#include "target_search_diagnostics.hpp"
#include "command_input.hpp"
#include "mail_runtime.hpp"
#include "execute_input_methods.hpp"
#include "exit_action_methods.hpp"
#include "item_charge_methods.hpp"
#include "combat_status_methods.hpp"
#include "command_dispatch_methods.hpp"
#include "quarter4_command_runtime.hpp"
#include "room_command_runtime.hpp"
#include "player_command_runtime.hpp"
#include "runtime_option_methods.hpp"
#include "related_methods.hpp"
#include "player_methods.hpp"
#include "native_dependency.hpp"
#include "native_command_trace.hpp"
#include "monster_runtime.hpp"
#include "host_buffer_statistics.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>

namespace wccmmud::runtime
{
    namespace
    {
        class InputAdapter final : public ExecuteInputRuntime,
                                   public RaceRecords,
                                   public UserAbilities,
                                   public ConfusionRuntime,
                                   public TextVariableRuntime,
                                   public ExitInterruptionOutput,
                                   public InputMatcher,
                                   public ActionExecutor,
                                   public ExitActionRuntime,
                                   public ItemChargeRuntime
        {
            public:
                InputAdapter(WorldRuntime &world, PlayerRecord &player, const std::string &line, RandomSource &random,
                             bool &fighting, AttackCommandState &attack, PlayerCommandHost &host)
                    : world_(world), player_(player), line_(line), input_(world.hostInput), random_(random),
                      fighting_(fighting), attack_(attack), host_(host),
                      textTrace_([this](std::string_view value) { append(value); },
                                 [this](int target) { tell_user(target); },
                                 [this] { return std::string_view(input_.input()); })
                {
                    input_.assign(line_);
                    state().pending.heads.resize(host_.peers.size(), nullptr);
                }

                ExecuteInputRuntime &executing()
                {
                    return *this;
                }

                CommandInput &commandInput()
                {
                    return input_;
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

                const ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return world_.content.get_class_data(number);
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return world_.content.get_race_data(number);
                }

                std::int16_t sameto(const char *a, const char *b) override
                {
                    return world_.sameto(a, b);
                }

                std::int16_t sameas(const char *a, const char *b) override
                {
                    return world_.sameas(a, b);
                }

                const char *skpwrd(const char *text) override
                {
                    while (*text && *text != ' ')
                    {
                        ++text;
                    }
                    return text;
                }

                const char *skpwht(const char *text) override
                {
                    return world_.skpwht(text);
                }

                char *lastWord(char *text) override
                {
                    char *last = text;
                    for (char *cursor = text; *cursor; ++cursor)
                    {
                        if (std::isspace(static_cast<unsigned char>(*cursor)) && cursor[1] &&
                            !std::isspace(static_cast<unsigned char>(cursor[1])))
                        {
                            last = cursor + 1;
                        }
                    }
                    return last;
                }

                int argumentCount() const override
                {
                    return input_.count();
                }

                const char *argument(int index) const override
                {
                    return index < 0 ? "" : input_.argument(index);
                }

                char *input() override
                {
                    return input_.argument(0);
                }

                void restoreInput() override
                {
                    input_.restore();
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

                void prfPrompt(int user) override
                {
                    append(host_.prompt(user));
                }

                void prf_prompt(int user) override
                {
                    prfPrompt(user);
                }

                void setEcho(int user, bool enabled) override
                {
                    host_.peers.at(user).state->echo = enabled;
                }

                void echoNoInput(int user) override
                {
                    setEcho(user, true);
                }

                void updateDiagnosticDisplay(std::int32_t value) override
                {
                    updateNativeDiagnosticPhase(world_, value, currentUser());
                }

                bool bufferDiagnosticsEnabled() const override
                {
                    return world_.sysop.extendedDiagnostics != 0;
                }

                std::uint8_t diagnosticMode(int user) const override
                {
                    return host_.peers.at(user).state->access.diagnosticAt00;
                }

                void clearStatistics() override
                {
                    auto caches = worldBufferCaches(world_);
                    HostBufferStatisticsClock clock(world_);
                    clear_statistics(world_.bufferStatistics, caches, world_.bankbooks, world_.messages, world_.gangs,
                                     clock, static_cast<ExecuteInputRuntime &>(*this));
                }

                void displayBufferStatistics() override
                {
                    auto caches = worldBufferCaches(world_);
                    HostBufferStatisticsClock clock(world_);
                    display_buffer_statistics(world_.bufferStatistics, caches, world_.bankbooks, world_.messages,
                                              world_.gangs, clock, static_cast<ExecuteInputRuntime &>(*this));
                }

                void hostInputTransition(int, std::int32_t, std::int32_t) override
                {
                } // Transport already completed this input line.

                std::uint8_t hostUserFlags() const override
                {
                    return static_cast<std::uint8_t>(state().host.flagsAt00);
                }

                void clearRuntimeInputBits(int user, std::uint32_t mask) override
                {
                    auto &scratch = *host_.peers.at(user).state;
                    scratch.scratch.flagsAt00 &= ~mask;
                }

                void internalError(const char *operation, int user) override
                {
                    reportNativeInternalError(world_, user, operation, host_, buffer_);
                }

                void setOptionMessageBank() override
                {
                } // This host has no WG message-bank stack.

                void resetMessageBank() override
                {
                }

                void displayRoomDescription(int user, bool longer, bool peek, int excluded) override
                {
                    if (peek || excluded != -1)
                    {
                        throw NativeDependencyError(
                            "Input room preview requires the native excluded-exit display adapter");
                    }
                    flush();
                    displayRoomUser(world_, user, longer, random_, host_);
                }

                bool pendingCommands(int user) const override
                {
                    return commands_pending(user, state().pending);
                }

                void addDelayedCommand() override
                {
                    flush();
                    queuePlayerCommand(line_, world_, player_, random_, fighting_, attack_, host_);
                }

                int findTextVariable(std::string_view name) override
                {
                    return findHostTextVariable(world_, host_, name);
                }

                std::uint32_t callTextVariable(int index) override
                {
                    return invokeHostTextVariable(host_, index);
                }

                void stopUsersExit(int user) override
                {
                    stop_users_exit(user, executing(), *this, *this);
                }

                void update_dynamic_stats(PlayerRecord *player) override
                {
                    wccmmud::update_dynamic_stats(player, world_.content, world_.content, world_.content,
                                                  world_.content);
                }

                std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                                    std::uint32_t secondary, std::int32_t *value) override
                {
                    return wccmmud::get_user_ability_value(ability, user, player, secondary, value, executing(),
                                                           world_.content, world_.content, world_.content,
                                                           world_.content);
                }

                bool checkConfusion(int user, PlayerRecord &player) override
                {
                    return check_confusion(user, &player, executing(), *this, world_.messages, executing(), *this,
                                           random_);
                }

                void appendNameFormat(std::string_view format, const char *name) override
                {
                    const std::string terminated(format);
                    const auto count = std::snprintf(nullptr, 0, terminated.c_str(), name);
                    if (count < 0)
                    {
                        throw NativeDependencyError("Input name formatter failed");
                    }
                    std::vector<char> bytes(static_cast<std::size_t>(count) + 1);
                    std::snprintf(bytes.data(), bytes.size(), terminated.c_str(), name);
                    append({bytes.data(), static_cast<std::size_t>(count)});
                }

                void appendDirectionFormat(std::string_view format, std::string_view direction) override
                {
                    const std::string terminated(format), name(direction);
                    const auto count = std::snprintf(nullptr, 0, terminated.c_str(), name.c_str());
                    if (count < 0)
                    {
                        throw NativeDependencyError("Input direction formatter failed");
                    }
                    std::vector<char> bytes(static_cast<std::size_t>(count) + 1);
                    std::snprintf(bytes.data(), bytes.size(), terminated.c_str(), name.c_str());
                    append({bytes.data(), static_cast<std::size_t>(count)});
                }

                void appendItemFormat(std::string_view format, const char *item) override
                {
                    appendNameFormat(format, item);
                }

                void appendPlayerItemFormat(std::string_view format, const char *player, const char *item) override
                {
                    const std::string terminated(format);
                    const auto count = std::snprintf(nullptr, 0, terminated.c_str(), player, item);
                    if (count < 0)
                    {
                        throw NativeDependencyError("Input item formatter failed");
                    }
                    std::vector<char> bytes(static_cast<std::size_t>(count) + 1);
                    std::snprintf(bytes.data(), bytes.size(), terminated.c_str(), player, item);
                    append({bytes.data(), static_cast<std::size_t>(count)});
                }

                bool itemOwnerLoggingEnabled() const override
                {
                    return world_.trackLimitedItemOwners();
                }

                void logItemOwner(std::string_view line) override
                {
                    world_.logLimitedItemOwner(line);
                }

                void scheduleBackgroundExitUpdate(std::int32_t seconds) override
                {
                    world_.exitDeadlines.push_back(world_.elapsedMilliseconds +
                                                   static_cast<std::uint64_t>(std::max(0, seconds)) * 1000);
                }

                void moveMonsterForExit(std::uint32_t monster, std::int32_t direction, int user, bool follower) override
                {
                    moveWorldMonster(world_, monster, direction, user, follower, random_, host_, buffer_);
                }

                std::uint32_t handleCommands(MultipleOptions &) override
                {
                    flush();
                    std::string changed;
                    const auto result =
                        handlePlayerCommand(world_, player_, line_, random_, fighting_, attack_, host_, &changed);
                    if (changed != line_)
                    {
                        line_ = changed;
                        input_.assign(line_);
                    }
                    return result;
                }

                std::uint32_t cmdQuit(PlayerRecord &) override
                {
                    flush();
                    return quitPlayerCommand(world_, player_, random_, fighting_, attack_, host_);
                }

                void moveUser(int user, std::int32_t direction, std::int32_t mode) override
                {
                    flush();
                    moveRoomUser(world_, user, direction, mode, random_, host_);
                }

                const MessageRecord *getMessageData(std::uint32_t number) override
                {
                    return world_.messages.get_message_data(number);
                }

                void performExitAction(RoomRecord *room, std::uint32_t message, std::int32_t action,
                                       std::int32_t exit) override
                {
                    perform_exit_action(room, message, action, exit, world_.exits, world_.messages, *this);
                }

                bool deductItemCharge(int user, ItemRecord *item, std::int32_t &uses) override
                {
                    return deduct_item_charge(user, item, uses, world_.content, world_.messages, world_,
                                              static_cast<ItemChargeRuntime &>(*this));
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

                std::uint8_t performMatchedAction(int user, std::string actions) override
                {
                    return performRoomMatchedAction(world_, user, std::move(actions), random_, host_, buffer_, *this);
                }

                std::uint8_t performMatchedActionBuffer(int user, char *actions) override
                {
                    return performRoomMatchedActionBuffer(world_, user, actions, random_, host_, buffer_, *this);
                }

                CommandTrace *textActionTrace(int user) override
                {
                    return diagnosticMode(user) != 0 ? &textTrace_ : nullptr;
                }

                bool performSpecialCommand(int user, std::uint32_t block) override
                {
                    return wccmmud::perform_special_command(user, block, world_.content, *this, *this) != 0;
                }

                std::uint32_t cmdCast(PlayerRecord *, std::uint32_t command, int offset, MultipleOptions &) override
                {
                    flush();
                    return handleSharedCastCommand(world_, player_, command, offset, line_, random_, host_);
                }

                bool profane(const char *text) override
                {
                    return world_.profanity.match(text) != 0;
                }

                std::uint32_t handleLjnActions(MultipleOptions &) override
                {
                    flush();
                    return handleQuarter4Emote(world_, line_, host_);
                }

                std::uint32_t tellRoom(std::uint32_t map, std::uint32_t room, int first, int second, int visibility,
                                       std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    const auto count = broadcastQuarter4Room(world_, buffer_, map, room, first, second, visibility,
                                                             blind, prompt, colour, host_);
                    buffer_.clear();
                    return count;
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int first, int second, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    (void)tellRoom(map, room, first, second, visibility, blind, prompt, colour);
                }

                bool searchDiagnosticsEnabled(int user) const override
                {
                    return diagnosticMode(user) != 0;
                }

                void reportMissingInventoryItem(int user, std::uint32_t item) override
                {
                    char message[64]{};
                    std::snprintf(message, sizeof message, "find_item: Item not found: %d",
                                  static_cast<int>(static_cast<std::int32_t>(item)));
                    internalError(message, user);
                }

                void reportInventorySearch(std::string_view line) override
                {
                    append(formatInventorySearchDiagnostic(line));
                    tell_user(currentUser());
                }

            private:
                PlayerCommandState &state() const
                {
                    return *host_.peers.at(host_.currentUser).state;
                }

                WorldRuntime &world_;
                PlayerRecord &player_;
                std::string line_;
                CommandInput &input_;
                RandomSource &random_;
                bool &fighting_;
                AttackCommandState &attack_;
                PlayerCommandHost &host_;
                std::string buffer_;
                HostCommandTrace textTrace_;
        };
    } // namespace

    std::uint32_t handlePlayerInput(WorldRuntime &world, PlayerRecord &player, const std::string &line,
                                    RandomSource &random, bool &fighting, AttackCommandState &attack,
                                    PlayerCommandHost &host, bool pending)
    {
        InputAdapter adapter(world, player, line, random, fighting, attack, host);
        MailInputScope mailInput(host, adapter.commandInput());
        // TALKCHAR and YELLCHAR are supplied by translated target-package settings.
        ExecuteInputSettings settings{world.settings.profanityFilter, world.settings.talkCharacterByte,
                                      world.settings.yellCharacterByte};
        MultipleOptions options;
        // Standalone host policy: native EBP-0x28 has no defined initial value.
        // Strict native/oracle callers supply observed frame bytes instead.
        try
        {
            const auto result =
                execute_input(pending, options, settings, ExecuteInputFrameResidue{0}, adapter.executing());
            adapter.flush();
            return result;
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
    }
} // namespace wccmmud::runtime
