#include "room_command_runtime.hpp"
#include "observed_cast_frame_runtime.hpp"
#include "target_search_diagnostics.hpp"
#include "load_player_methods.hpp"
#include "host_text.hpp"
#include "player_command_runtime.hpp"
#include "command_input.hpp"
#include "mail_runtime.hpp"
#include "following_methods.hpp"
#include "item_charge_methods.hpp"
#include "look_command.hpp"
#include "long_text_methods.hpp"
#include "main_command_parser.hpp"
#include "monster_methods.hpp"
#include "monster_runtime.hpp"
#include "party_methods.hpp"
#include "room_display_methods.hpp"
#include "related_methods.hpp"
#include "runtime_helpers.hpp"
#include "shop_command_methods.hpp"
#include "simple_command_methods.hpp"
#include "status_runtime.hpp"
#include "user_movement_methods.hpp"
#include "action_target_methods.hpp"
#include "action_helpers.hpp"
#include "tfs_text_reader.hpp"
#include "native_dependency.hpp"
#include "native_command_trace.hpp"
#include "spell_output_runtime.hpp"
#include "combat_status_methods.hpp"
#include "tracking_methods.hpp"
#include "room_item_cleanup_methods.hpp"
#include "quarter4_command_runtime.hpp"
#include "native_colour_palette.hpp"
#include "matched_action_methods.hpp"
#include "exit_action_methods.hpp"
#include "combat_resolution_runtime.hpp"
#include "combat_resolution_methods.hpp"
#include "diagnostic_methods.hpp"
#include "original_ability_names.hpp"
#include "exit_spell_methods.hpp"
#include "utility_methods.hpp"
#include "cast_command_methods.hpp"
#include "player_target_cast_methods.hpp"
#include "monster_target_cast_methods.hpp"
#include "item_target_cast_methods.hpp"
#include "player_methods.hpp"
#include "use_command_methods.hpp"
#include "use_no_target_methods.hpp"
#include "misc_methods.hpp"
#include "monster_substring_matcher.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <unordered_map>

namespace wccmmud::runtime
{
    namespace
    {
        template <class... Args> std::string importedFormat(std::string_view format, Args... args)
        {
            const std::string terminated(format);
            const int length = std::snprintf(nullptr, 0, terminated.c_str(), args...);
            if (length < 0)
            {
                throw std::runtime_error("Host format conversion failed");
            }
            std::vector<char> bytes(static_cast<std::size_t>(length) + 1);
            std::snprintf(bytes.data(), bytes.size(), terminated.c_str(), args...);
            return {bytes.data(), static_cast<std::size_t>(length)};
        }

        // Original control flow stays in server/native. All users share the same
        // mutable room/shop/item records and the host's stable terminal slots.
        class RoomCommandAdapter final : public RoomDisplayRuntime,
                                         public MoveUserRuntime,
                                         public LookCommandRuntime,
                                         public MoveCommandRuntime,
                                         public DragCommandRuntime,
                                         public FollowingRuntime,
                                         public FollowingMonsterRuntime,
                                         public ActionTargetRuntime,
                                         public ShopItemDisplayRuntime,
                                         public CoinDescriptionOutput,
                                         public MonsterQuestionRuntime,
                                         public MonsterDescriptionRuntime,
                                         public ItemChargeRuntime,
                                         public MonsterFreeAttackRuntime,
                                         public InputMatcher,
                                         public ActionExecutor,
                                         public MovementRuntime,
                                         public RobCommandRuntime,
                                         public RobUserRuntime,
                                         public SearchCommandRuntime,
                                         public HiddenExitSearchRuntime,
                                         public SneakCommandRuntime,
                                         public AidCommandRuntime,
                                         public TrackCommandRuntime,
                                         public DisarmCommandRuntime,
                                         public MonsterThreats,
                                         public AutocombatDisplayRuntime,
                                         public RoomCastRuntime,
                                         public CastSpellApplicationRuntime,
                                         public PlayerSpellDisplayRuntime,
                                         public LoadPlayerRuntime,
                                         public RemoveArmourRuntime,
                                         public ReadyWeaponRuntime,
                                         public RoomItemCleanupRuntime,
                                         public RoomItemPlacement,
                                         public ExitActionRuntime
        {
            public:
                RoomCommandAdapter(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                   const std::string &line = {}, std::string *sharedOutput = nullptr,
                                   InputMatcher *sharedMatcher = nullptr)
                    : world_(world), random_(random), host_(host), input_(line), combat_(host.peers.size()),
                      names_(world.currencyNames()), loadScratch_(host.peers.size()),
                      buffer_(sharedOutput ? *sharedOutput : localBuffer_), sharedMatcher_(sharedMatcher),
                      textActionTrace_([this](std::string_view value) { append(value); },
                                       [this](int target) { tell_user(target); },
                                       [this] { return std::string_view(input_.input()); })
                {
                    for (int user = 0; user < terminalCount(); ++user)
                    {
                        if (host_.peers[user].fighting && *host_.peers[user].fighting)
                        {
                            push_autocombat(user, combat_);
                        }
                    }
                    world_.evil.terminalCount = terminalCount();
                }

                CommandInput &commandInput()
                {
                    return input_;
                }

                void reportInternalError(std::string_view text, int user)
                {
                    const std::string terminated(text);
                    reportNativeInternalError(world_, user, terminated.c_str(), host_, buffer_);
                }

                RoomDisplayRuntime &display()
                {
                    return *this;
                }

                MoveUserRuntime &moving()
                {
                    return *this;
                }

                ActionTargetRuntime &targeting()
                {
                    return *this;
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                int findTextVariable(std::string_view name)
                {
                    return findHostTextVariable(world_, host_, name);
                }

                std::uint32_t callTextVariable(int index)
                {
                    return invokeHostTextVariable(host_, index);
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

                void clearTerminalOutput(int user)
                {
                    if (!host_.clearTerminalOutput)
                    {
                        throw NativeDependencyError("Attack interruption requires host output cancellation");
                    }
                    host_.clearTerminalOutput(user);
                }

                void injectTerminalStatus(int user, int status)
                {
                    if (!host_.injectTerminalStatus)
                    {
                        throw NativeDependencyError("Attack interruption requires WG terminal status injection");
                    }
                    host_.injectTerminalStatus(user, status);
                }

                void transmitCurrentOutputBuffer(int user)
                {
                    host_.transmitBbs(user, buffer_);
                }

                void clearTerminalInput(int user)
                {
                    if (!host_.clearTerminalInput)
                    {
                        throw NativeDependencyError("Attack interruption requires host input cancellation");
                    }
                    host_.clearTerminalInput(user);
                }

                AutocombatState &combatState()
                {
                    if (!host_.autocombat)
                    {
                        return combat_;
                    }
                    usedSharedCombat_ = true;
                    return *host_.autocombat;
                }

                void synchronizeCombatFlags()
                {
                    if (usedSharedCombat_ && host_.autocombat)
                    {
                        for (int user = 0; user < terminalCount(); ++user)
                        {
                            if (host_.peers[user].fighting)
                            {
                                *host_.peers[user].fighting = is_inside_autocombat(user, *host_.autocombat);
                            }
                        }
                    }
                }

                void flush()
                {
                    synchronizeCombatFlags();
                    if (!buffer_.empty())
                    {
                        tell_user(currentUser());
                    }
                }

                template <class Call> auto boundary(Call &&call) -> decltype(call())
                {
                    try
                    {
                        return call();
                    }
                    catch (const NativeDependencyError &)
                    {
                        flush();
                        throw;
                    }
                }

                void tell(int user, std::string_view text) override
                {
                    append(text);
                    tell_user(user);
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int excluded, int secondExcluded, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    broadcastQuarter4Room(world_, buffer_, map, room, excluded, secondExcluded, visibility, blind,
                                          prompt, colour, host_);
                    buffer_.clear();
                }

                PlayerRecord *get_player(int user) override
                {
                    return lookupNativePlayerSlot(host_, user,
                                                  [this](std::string_view text, int recipient)
                                                  { world_.internal_error(text, recipient); });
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

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                ShopRecord *get_shop_data(std::uint32_t number) override
                {
                    return world_.get_shop_data(number);
                }

                const ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return world_.content.get_item_data(number);
                }

                const SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    return world_.content.get_spell_data(number);
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return world_.content.get_race_data(number);
                }

                const ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return world_.content.get_class_data(number);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                {
                    return world_.content.get_known_monster_data(number);
                }

                const MonsterRecord *get_monster_data(std::uint32_t number) override
                {
                    return world_.get_monster_data(number);
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t last) override
                {
                    return random_.genrdn(first, last);
                }

                std::int16_t sameto(const char *a, const char *b) override
                {
                    return world_.sameto(a, b);
                }

                std::int16_t sameas(const char *a, const char *b) override
                {
                    return world_.sameas(a, b);
                }

                const char *skpwrd(const char *p) override
                {
                    return world_.skpwrd(p);
                }

                const char *skpwht(const char *p) override
                {
                    return world_.skpwht(p);
                }

                std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                                    std::uint32_t secondary, std::int32_t *value) override
                {
                    return wccmmud::get_user_ability_value(ability, user, player, secondary, value, display(),
                                                           world_.content, world_.content, world_.content,
                                                           world_.content);
                }

                bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *player) override
                {
                    return user_has_ability(ability, user, player, display(), world_.content, world_.content,
                                            world_.content, world_.content);
                }

                int argumentCount() const override
                {
                    return input_.count();
                }

                const char *argument(int index) const override
                {
                    return index < 0 ? "" : input_.argument(index);
                }

                const char *argument(std::size_t index) const override
                {
                    return input_.argument(index);
                }

                void rstrin() override
                {
                    input_.restore();
                }

                void parseArguments()
                {
                    input_.parse();
                }

                MultipleOptions &spellCommandOptions()
                {
                    return options_;
                }

                std::uint32_t parseCommand(std::int32_t &code, const char *token) override
                {
                    std::string padded(token);
                    padded.resize(std::max<std::size_t>(16, padded.size() + 1), '\0');
                    return wccmmud::parse_command(code, padded.c_str());
                }

                std::uint32_t parse_command(std::int32_t &code, const char *token) override
                {
                    return parseCommand(code, token);
                }

                bool diagnosticsEnabled(int user) const override
                {
                    return diagnosticMode(user) != 0;
                }

                std::int16_t acquirePlayerLock(int user, PlayerRecord &player) override
                {
                    if (!host_.store || user < 0 || user >= terminalCount())
                    {
                        return 0;
                    }
                    auto &state = *host_.peers.at(user).state;
                    // The native root has cleared these words before its acquire callback.
                    // Keep the existing shared TOP/GANG/SYSOP views visible at that boundary.
                    state.scratch.flagsAt00 = loadScratch_.at(user).valueAt00;
                    state.sysopScratch.reportPositionAt04 = loadScratch_.at(user).valueAt04;
                    state.sysopScratch.reportTargetAt08 = loadScratch_.at(user).valueAt08;
                    const auto account = host_.peers[user].account;
                    const auto *stored = account.empty() ? nullptr : host_.store->find(account);
                    if (!stored)
                    {
                        return 0;
                    }
                    player = *stored;
                    return 1;
                }

                bool hasAccountRecord(int user) const override
                {
                    return host_.store && user >= 0 && user < terminalCount() && !host_.peers[user].account.empty() &&
                           host_.store->find(host_.peers[user].account);
                }

                PlayerCreationScratch &playerRuntimeScratch(int user) override
                {
                    return loadScratch_.at(user);
                }

                std::uint16_t today() override
                {
                    if (!host_.today)
                    {
                        throw NativeDependencyError("Player load requires host packed date");
                    }
                    return host_.today();
                }

                bool addonIsAvailable(std::uint32_t mapNumber) override
                {
                    return addonAvailable(mapNumber);
                }

                std::uint8_t accountSex(int user) override
                {
                    const auto *player = get_player(user);
                    return player ? player->sex : 0;
                }

                void depad(std::string &text) override
                {
                    depadText(text);
                }

                void setCurrentUserAlias(std::string_view alias) override
                {
                    host_.peers.at(currentUser()).state->userAlias = alias;
                }

                std::int16_t loadPlayer(int user)
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Player load requires stored-player records");
                    }
                    RecordDynamicPlayerStats dynamic(world_.content, world_.content, world_.content, world_.content);
                    LoadPlayerServices services{dynamic,      world_.content, *host_.store, world_.bankbooks,
                                                world_.gangs, *this,          equipment_};
                    LoadPlayerSettings settings{};
                    settings.normalStartRoom = world_.deathSettings.normalStartRoom;
                    settings.evilStartRoom = world_.deathSettings.evilStartRoom;
                    const auto result = load_player(user, services, *this, settings);
                    flush();
                    return result;
                }

                bool canMoveDirection(const PlayerRecord &p, std::int32_t direction) override
                {
                    return player_can_move_direction(&p, static_cast<std::size_t>(direction), moving());
                }

                void updateEncumbrance(PlayerRecord &p) override
                {
                    get_encumbrance_percent(-1, &p, display(), display());
                }

                void addDelay(int user, std::uint8_t amount) override
                {
                    add_delay(user, amount, display(), static_cast<TrackCommandRuntime &>(*this));
                }

                void setEcho(int user, bool enabled) override
                {
                    host_.peers.at(user).state->echo = enabled;
                }

                void removeFromGroup(int user) override
                {
                    remove_from_group(user, display(), display());
                }

                void stopFollowing(int leader, int follower) override
                {
                    stop_following(leader, follower, *this);
                }

                void prfPrompt(int user) override
                {
                    append(host_.prompt(user));
                }

                void prf_prompt(int user) override
                {
                    prfPrompt(user);
                }

                bool arenaDragRestrictionEnabled() const override
                {
                    return world_.deathSettings.arenaRescueEnabled;
                }

                bool isInsideAutocombat(int user) const override
                {
                    return is_inside_autocombat(user, host_.autocombat ? *host_.autocombat : combat_);
                }

                void displayAutocombatBroken(int user, bool announce) override
                {
                    display_autocombat_broken(user, announce, display(), *this);
                }

                int maximumTerminalNumber() const override
                {
                    return terminalCount();
                }

                void updateTopList(int user) override
                {
                    if (!host_.rankings)
                    {
                        throw NativeDependencyError("Combat interruption requires the shared rankings");
                    }
                    update_top_list(user, *host_.rankings, display());
                }

                void askMonsterAQuestion(std::uint32_t number, const char *question) override
                {
                    std::string writableQuestion(question ? question : "");
                    ask_monster_a_question(number, question ? writableQuestion.data() : nullptr, world_, world_.content,
                                           *this, world_, *this);
                }

                void killAutocombat(int user, bool clamp) override
                {
                    if (!host_.autocombat)
                    {
                        throw NativeDependencyError(
                            "Room equipment/combat interruption requires shared autocombat state");
                    }
                    kill_autocombat(user, clamp, combatState(), display());
                    if (host_.peers.at(user).fighting)
                    {
                        *host_.peers.at(user).fighting = is_inside_autocombat(user, *host_.autocombat);
                    }
                }

                bool monster_could_attack(int user, PlayerRecord *player) override
                {
                    return wccmmud::monster_could_attack(user, player, display(), display(), display(), targeting(),
                                                         targeting(), world_);
                }

                TrackTargetResult findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                   std::uint32_t flags) override
                {
                    std::int32_t type = 0, ordinal = 0;
                    std::uint32_t auxiliary = 0;
                    const auto number = findActionTarget(room, map, query, type, auxiliary, ordinal, flags);
                    return {number, static_cast<std::uint32_t>(type)};
                }

                TrackTargetResult findAnyActionTarget(std::uint32_t, std::uint32_t, const char *query) override
                {
                    MonsterSubstringMatcher monsterNames(world_);
                    auto &targets = static_cast<ActionTargetRuntime &>(*this);
                    std::int32_t type = 0;
                    const auto number = find_any_action_target(
                        query, &type, static_cast<GameSessions &>(targets), static_cast<PlayerRecords &>(targets),
                        world_.monsterCache, monsterNames, static_cast<TextPrimitives &>(targets));
                    return {number, static_cast<std::uint32_t>(type)};
                }

                void terminateMultipleMatches(bool discard) override
                {
                    terminate_multiple_matches(discard ? 1 : 0, options_, display());
                }

                void appendNameFormat(std::string_view format, const char *name) override
                {
                    append(importedFormat(format, name));
                }

                void moveUser(int user, std::int32_t direction, std::int32_t mode) override
                {
                    move(user, static_cast<std::uint32_t>(direction), mode);
                }

                void roomCastOnUser(int user, std::uint16_t spell) override
                {
                    wccmmud::room_cast_on_user(user, spell, *this);
                }

                // Room-spell callees operate on the same records and output stream as movement.
                bool roomAbilityDiagnostics(int user) const override
                {
                    return diagnosticMode(user) == 1;
                }

                void traceRoomAbility(int user, std::uint16_t ability, std::int32_t value) override
                {
                    append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
                    append(originalAbilityName(ability));
                    append(" (");
                    append(std::to_string(value));
                    append(")\r");
                    tell_user(user);
                }

                void resetRoomAbilityState() override
                {
                    world_.roomSpells.applied = false;
                    world_.roomSpells.destinationRoom = world_.roomSpells.destinationMap = 0;
                }

                bool roomAbilityApplied() const override
                {
                    return world_.roomSpells.applied;
                }

                void setRoomAbilityApplied(bool value) override
                {
                    world_.roomSpells.applied = value;
                }

                MessageCache &roomMessageCache() override
                {
                    return world_.messages;
                }

                std::uint32_t pendingDestinationRoom() const override
                {
                    return world_.roomSpells.destinationRoom;
                }

                std::uint32_t pendingDestinationMap() const override
                {
                    return world_.roomSpells.destinationMap;
                }

                void setPendingDestinationRoom(std::uint32_t value) override
                {
                    world_.roomSpells.destinationRoom = value;
                }

                void setPendingDestinationMap(std::uint32_t value) override
                {
                    world_.roomSpells.destinationMap = value;
                }

                bool destinationMapAvailable(std::uint32_t map) override
                {
                    return addonAvailable(map);
                }

                void stopFollowers(int user) override
                {
                    stop_following(user, -1, *this);
                }

                void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map, bool peek) override
                {
                    set_player_room(user, room, map, peek ? 1 : 0, display(), world_, moveSettings().roomChange,
                                    moving());
                }

                void appendRoomSpellFormat(std::string_view pattern, std::string_view room, std::string_view spell,
                                           std::int32_t value) override
                {
                    append(importedFormat(pattern, std::string(room).c_str(), std::string(spell).c_str(), value));
                }

                void appendValueFormat(std::string_view pattern, std::int32_t value) override
                {
                    append(importedFormat(pattern, value));
                }

                bool failureMessageAlreadyTold() const override
                {
                    return world_.roomSpells.told.at485964 != 0;
                }

                std::string_view spellColour(std::uint8_t palette, bool restorative) const override
                {
                    return nativeColourSequence(restorative ? 6 : 7, palette);
                }

                void displaySpellSuccess(int caster, int target, const SpellRecord &spell, const PlayerRecord *source,
                                         const char *name, std::int32_t value) override
                {
                    display_spell_success(caster, target, &spell, source, name, value, world_.roomSpells.told,
                                          world_.content, world_.messages,
                                          static_cast<PlayerSpellDisplayRuntime &>(*this));
                }

                std::int32_t addRoomDurationSpell(int user, const SpellRecord &spell, std::int32_t value,
                                                  bool replace) override
                {
                    return add_cast_spell_to_user(user, spell.number, spell.durationAtCE, value, &spell, -1, nullptr,
                                                  replace, display(),
                                                  static_cast<CastSpellApplicationRuntime &>(*this));
                }

                void knockPlayerDown(PlayerRecord &player) override
                {
                    knock_player_down(-1, &player, display(), static_cast<RemoveArmourRuntime &>(*this));
                }

                MonsterRecord *mutableMonsterData(std::uint32_t number) override
                {
                    return world_.activeMonsterForUpdate(number);
                }

                void calculateSecondaryStats(int user, std::uint8_t mode) override
                {
                    RecordDynamicPlayerStats dynamic(world_.content, world_.content, world_.content, world_.content);
                    calculate_secondary_stats(user, mode, display(), world_.content, world_.content, world_.content,
                                              world_.content, dynamic);
                }

                void calculateSecondaryStats(int user, std::int32_t mode) override
                {
                    calculateSecondaryStats(user, static_cast<std::uint8_t>(mode));
                }

                std::int32_t deathHealthThreshold() const override
                {
                    return world_.deathSettings.lethalHealthThreshold;
                }

                void removeArmour(int user, const char *name, bool force) override
                {
                    remove_armour(user, name, force, display(), world_.content, options_, *this);
                }

                ItemRecord *findWornInventoryItem(int user, const char *query, std::int32_t &uses, std::int32_t &words,
                                                  std::uint8_t &slot, std::int32_t &count, std::uint32_t flags) override
                {
                    std::string writable(query);
                    return const_cast<ItemRecord *>(find_item_in_inventory(user, writable.data(), &uses, &words, &slot,
                                                                           &count, flags, options_, targeting()));
                }

                ItemRecord *findInventoryItem(int user, const char *query, std::int32_t &uses, std::uint8_t &first,
                                              std::uint8_t &second, std::uint32_t &count, std::uint32_t flags) override
                {
                    std::int32_t words = 0, matches = static_cast<std::int32_t>(count);
                    auto *item = findWornInventoryItem(user, query, uses, words, second, matches, flags);
                    first = static_cast<std::uint8_t>(words);
                    count = static_cast<std::uint32_t>(matches);
                    return item;
                }

                void readyWeapon(int user, const char *query, ItemRecord *item) override
                {
                    ready_weapon(user, query, item, display(), world_.content, options_, *this);
                }

                bool userCanUse(const PlayerRecord &player, const ItemRecord &item) override
                {
                    return user_can_use(&player, &item, display(), world_.content, world_.content, world_.content,
                                        world_.content, equipment_, display());
                }

                bool userCanUseSpell(const PlayerRecord &player, const SpellRecord &spell)
                {
                    return user_can_use_spell(&player, &spell, world_.content, world_.content, equipment_, display());
                }

                bool isWeaponTooFast(PlayerRecord &player) override
                {
                    for (auto &peer : host_.peers)
                    {
                        if (peer.player == &player && peer.attack)
                        {
                            return runtimeWeaponTooFast(world_.data, player, *peer.attack, random_, &world_.messages);
                        }
                    }
                    throw NativeDependencyError("Weapon speed requires the target's attack state");
                }

                bool removeInventoryItem(int user, std::uint32_t item, std::int32_t &uses) override
                {
                    return remove_item_from_inventory(user, item, &uses, nullptr, display(), world_.content, world_,
                                                      static_cast<ItemChargeRuntime &>(*this));
                }

                ItemRecord *getItemForUpdate(std::uint32_t number) override
                {
                    return const_cast<ItemRecord *>(world_.content.get_item_data(number));
                }

                int addItemToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden,
                                  std::int32_t uses) override
                {
                    return add_item_to_room(room, map, item, hidden, uses, world_, world_.content, world_,
                                            static_cast<ItemChargeRuntime &>(*this));
                }

                void destroyRoomItem(std::uint32_t room, std::uint32_t map, std::uint32_t item) override
                {
                    remove_item_from_room_slots(room, map, item, *this, world_,
                                                static_cast<ItemChargeRuntime &>(*this));
                }

                void transferRoomContents(std::uint32_t room, std::uint32_t map, std::uint32_t destination) override
                {
                    transfer_room_currency_and_limited_items(room, map, destination, *this, world_,
                                                             static_cast<ItemChargeRuntime &>(*this),
                                                             world_.roomSpells.disposal, *this);
                }

                void performTextBlockAsSpecialCommand(int user, std::int32_t block) override
                {
                    perform_text_block_as_special_command(user, block, world_.content, *this);
                }

                void terminatePlayerSpell(int user, PlayerRecord &player, const SpellRecord &spell, std::int16_t value,
                                          bool expired) override
                {
                    perform_spell_termination_player_upkeep(user, &player, &spell, value, expired, *this);
                }

                void tellUser(int user) override
                {
                    tell_user(user);
                }

                void appendSpellTerminationText(std::string_view text) override
                {
                    append(text);
                }

                void displaySpellTermination(int user, const SpellRecord &spell, std::uint32_t number) override
                {
                    emitSpellTermination(user, spell, number, world_.messages, *this);
                }

                std::uint8_t castNoTarget(const SpellRecord *spell, int user, std::uint8_t mode,
                                          NoTargetCastFrameResidue frame = {});
                std::uint8_t castPlayerTarget(const SpellRecord *, int, int, std::uint8_t, std::uint8_t);
                bool castMonsterTarget(const SpellRecord *, int, std::uint32_t, bool);
                std::uint32_t castItemTarget(const SpellRecord *, int, std::uint32_t, bool);
                std::uint32_t castCommand(PlayerRecord &, std::uint32_t, int);
                std::uint32_t useCommand(PlayerRecord &, std::int32_t);

                void castNoTargetSpellCopy(std::uint16_t number, int user, std::uint8_t mode) override
                {
                    auto *copy = world_.allocateSpellCopy(number);
                    if (!copy)
                    {
                        return;
                    }
                    try
                    {
                        castNoTarget(copy, user, mode);
                    }
                    catch (...)
                    {
                        // Host policy: return the loan when a missing native dependency
                        // is reported as a C++ exception. Native normal returns free below.
                        world_.freeSpellCopy(copy);
                        throw;
                    }
                    world_.freeSpellCopy(copy);
                }

                AutocombatState &sharedCastCombat()
                {
                    if (!host_.autocombat)
                    {
                        throw NativeDependencyError("Casting requires shared autocombat state");
                    }
                    return combatState();
                }

                SpellCombatServices &spellCombat()
                {
                    if (!spellCombat_)
                    {
                        spellCombat_ = makeSpellCombatServices(world_, random_, host_, buffer_);
                    }
                    return *spellCombat_;
                }

                std::uint32_t playerDeathResult(int user) const
                {
                    return spellCombat_ ? spellCombat_->playerDeathResult(user) : 0;
                }

                std::int32_t pickValidRandomDirection(std::uint32_t map, std::uint32_t room) override
                {
                    return pick_valid_random_direction(map, room, world_, random_);
                }

                void moveUser(int user, std::uint32_t direction, std::int32_t mode) override
                {
                    move(user, direction, mode);
                }

                void displayItemsInRoom(int user, int roomNumber, bool send, bool hidden) override
                {
                    auto *p = get_player(user);
                    auto *room = roomNumber == 0 ? nullptr : get_room_data(roomNumber, p->mapNumber);
                    RoomItemDisplayContext context{display(),
                                                   display(),
                                                   display(),
                                                   display(),
                                                   display(),
                                                   names_,
                                                   configuredRunicCurrencyName(),
                                                   world_.roomDisplayScratch,
                                                   display(),
                                                   display(),
                                                   display()};
                    display_items_in_room(user, room, send ? 1 : 0, hidden ? 1 : 0, context);
                }

                void searchForHiddenExits(int user, std::int32_t direction) override
                {
                    search_for_hidden_exits(user, direction, display(), display(), world_.exits, *this);
                }

                void scheduleBackgroundExitUpdate(std::int32_t seconds) override
                {
                    world_.exitDeadlines.push_back(world_.elapsedMilliseconds +
                                                   static_cast<std::uint64_t>(std::max(0, seconds)) * 1000);
                }

                MoveUserSettings moveSettings() const
                {
                    MoveUserSettings result;
                    result.roomChange.saveHitPointsOnType5Entry = world_.deathSettings.arenaRescueEnabled;
                    result.roomEntry.arenaTransitionsEnabled = world_.deathSettings.arenaRescueEnabled;
                    result.roomEntry.combatRoomPolicy = world_.settings.combatRoomPolicy;
                    return result;
                }

                std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t group,
                                              std::int32_t number, std::int32_t minimum, std::int32_t maximum,
                                              std::int32_t source, std::int32_t flag, bool bypass) override
                {
                    // Preserve the caller's native integer conversions and argument order.
                    flush();
                    return generateWorldMonster(world_, random_, host_, room, map, group,
                                                static_cast<std::uint32_t>(number), static_cast<std::uint32_t>(minimum),
                                                static_cast<std::uint32_t>(maximum), source,
                                                static_cast<std::uint8_t>(flag), bypass);
                }

                void room_cast_on_user(int user, std::uint16_t spell) override
                {
                    roomCastOnUser(user, spell);
                }

                void user_allowed_in_room(int user, std::uint32_t room, std::uint32_t map, std::uint16_t previousType,
                                          std::uint8_t skip) override
                {
                    wccmmud::user_allowed_in_room(user, room, map, previousType, skip != 0, combatState(),
                                                  world_.evil.entries, moveSettings().roomEntry, moving());
                }

                bool giveMonstersFreeAttack(int user) override
                {
                    return give_monsters_a_free_attack(user, display(), display(), display(), display(), *this);
                }

                void attackMonsterUser(std::uint32_t monster, int user) override
                {
                    auto *attack = host_.peers.at(user).attack;
                    if (!attack)
                    {
                        throw NativeDependencyError("Monster combat requires the target's attack state");
                    }
                    (void)combatState(); // Synchronize the existing shared queue after callbacks.
                    resolveMonsterUserCombat(world_, random_, *attack, host_, monster, user, buffer_);
                }

                void handleFollowingMonsters(int user, std::uint32_t map, std::uint32_t room,
                                             std::uint32_t direction) override
                {
                    handle_following_monsters(user, map, room, static_cast<int>(direction), *this);
                }

                void moveMonster(std::uint32_t monster, int direction, int user, bool follower) override
                {
                    moveWorldMonster(world_, monster, direction, user, follower, random_, host_, buffer_);
                }

                bool addonAvailable(std::uint32_t number) override
                {
                    // The recovered routine accepts built-in maps directly. Registered
                    // maps require the host turn number and original WCCADDON.SYS tokens.
                    return addon_is_available(number, world_.addonTurnNumber.c_str(), world_.addonEncoding,
                                              world_.addonCommands, display(), "WCCADDON.SYS");
                }

                void displayEntryMovement(int excluded, std::uint32_t room, std::uint32_t map) override
                {
                    display_entry_movement(excluded, room, map, moving(), static_cast<MoveCommandRuntime &>(*this));
                }

                void displayRoomDescription(int user, std::uint8_t longer, std::uint8_t peek, int excluded) override
                {
                    RoomDisplaySettings settings;
                    settings.diagnosticSuffix = world_.roomCache.maximumSlotIndex();
                    settings.defaultMapAfterInvalidRoom = world_.deathSettings.normalStartRoom;
                    settings.deathFreeRoomPolicy = world_.deathSettings.arenaRescueEnabled ? 1 : 0;
                    wccmmud::display_room_desc(user, longer, peek, excluded, settings, display());
                }

                void display_room_desc(int user, std::uint8_t longer, std::uint8_t peek, int excluded,
                                       std::uint8_t) override
                {
                    displayRoomDescription(user, longer, peek, excluded);
                }

                void resetOutputBufferPointer() override
                {
                    buffer_.clear();
                }

                void deductItemCharge(int user, const ItemRecord &item, std::int32_t &uses) override
                {
                    deduct_item_charge(user, const_cast<ItemRecord *>(&item), uses, display(), world_.messages, world_,
                                       static_cast<ItemChargeRuntime &>(*this));
                }

                bool itemOwnerLoggingEnabled() const override
                {
                    return world_.trackLimitedItemOwners();
                }

                void logItemOwner(std::string_view line) override
                {
                    world_.logLimitedItemOwner(line);
                }

                void appendItemFormat(std::string_view f, const char *item) override
                {
                    append(importedFormat(f, item));
                }

                void appendPlayerItemFormat(std::string_view f, const char *p, const char *item) override
                {
                    append(importedFormat(f, p, item));
                }

                bool roomDebugEnabled(int user) const override
                {
                    return diagnosticMode(user) != 0;
                }

                bool monsterErrorDiagnosticsEnabled() const override
                {
                    return world_.monsterGeneration.recoveryInProgress == 0; // 00482134
                }

                void appendRoomDebugLine(const RoomRecord &room) override
                {
                    // 00437009..00437034: spr(map), spr(room), prf(room, map).
                    const auto map = importedFormat("%lu", static_cast<unsigned long>(room.mapNumber));
                    const auto number = importedFormat("%lu", static_cast<unsigned long>(room.roomNumber));
                    append(importedFormat("DBG: %s Map: %s\r", number.c_str(), map.c_str()));
                }

                std::string_view formatInvalidRoomDiagnostic(std::uint32_t room, std::uint32_t map) override
                {
                    // Original 00436fb5: spr("Invalid room %d/%d", room, map).
                    formatted_ = importedFormat("Invalid room %d/%d", static_cast<std::int32_t>(room),
                                                static_cast<std::int32_t>(map));
                    return formatted_;
                }

                std::string_view formatMissingMonsterDiagnostic(std::uint32_t monster, std::uint32_t room,
                                                                std::uint32_t map, std::uint32_t suffix,
                                                                int slot) override
                {
                    formatted_ = importedFormat("mongone %lu in %lu:%lu (%lu:%lu)", static_cast<unsigned long>(monster),
                                                static_cast<unsigned long>(room), static_cast<unsigned long>(map),
                                                static_cast<unsigned long>(suffix),
                                                static_cast<unsigned long>(static_cast<std::uint32_t>(slot)));
                    return formatted_;
                }

                std::string_view formatMonsterRoomDiagnostic(std::uint32_t monster, std::uint32_t templateId,
                                                             const char *name, std::uint32_t monsterRoom,
                                                             std::uint32_t monsterMap, std::uint32_t room,
                                                             std::uint32_t map, std::int32_t suffix) override
                {
                    formatted_ = importedFormat(
                        "monbadroom %lu (%lu - %s) is %lu:%lu vs. %lu:%lu (%d)", static_cast<unsigned long>(monster),
                        static_cast<unsigned long>(templateId), name, static_cast<unsigned long>(monsterRoom),
                        static_cast<unsigned long>(monsterMap), static_cast<unsigned long>(room),
                        static_cast<unsigned long>(map), suffix);
                    return formatted_;
                }

                const CurrencyNames &currencyNames() const override
                {
                    return names_;
                }

                std::string_view configuredRunicCurrencyName() const override
                {
                    return names_.plural[4];
                }

                RoomItemDisplayScratch &roomItemDisplayScratch() override
                {
                    return world_.roomDisplayScratch;
                }

                MessageCache &messageCache() override
                {
                    return world_.messages;
                }

                const EvilEntry *evilEntries() const override
                {
                    return world_.evil.entries;
                }

                std::string_view sprUnsignedLong(std::uint32_t amount) override
                {
                    formatted_ = std::to_string(amount);
                    return formatted_;
                }

                void prfCurrencyLine(std::string_view amount, std::string_view name) override
                {
                    append(amount);
                    append(" ");
                    append(name);
                }

                void prfExitMessageLine(const char *f, const char *direction) override
                {
                    append(importedFormat(f, direction));
                }

                void configurePagination(int user, int first, int second, int third, std::string_view prompt) override
                {
                    // Preserve the host configuration. TCP pagination is an open host gap.
                    host_.peers.at(user).state->pagination = {first, second, third, std::string(prompt)};
                }

                void setTerminalTextSwitch(int user, int value) override
                {
                    host_.peers.at(user).state->terminalTextSwitch = value;
                }

                void depad(char *field) override
                {
                    depadText(field);
                }

                void displayLongText(std::uint32_t block, const char *suffix) override
                {
                    display_LONG_text(block, suffix, world_.content, *this);
                }

                void appendFormattedLongText(std::string_view f, const char *suffix) override
                {
                    append(importedFormat(f, suffix));
                }

                char lastOutputByte() const override
                {
                    return buffer_.empty() ? '\0' : buffer_.back();
                }

                bool openTextFile(const char *name) override
                {
                    return textFile_.open(world_.data.directory(), name);
                }

                bool readTextLine() override
                {
                    return textFile_.readLine();
                }

                int textFileState() const override
                {
                    return textFile_.state();
                }

                std::string_view textLine() const override
                {
                    return textFile_.line();
                }

                bool matchTextPrefix(const char *prefix, std::string_view &suffix) override
                {
                    return textFile_.matchPrefix(prefix, suffix);
                }

                void abortTextFile() override
                {
                    textFile_.abort();
                }

                void internalError(std::string_view text, int user) override
                {
                    reportInternalError(text, user);
                }

                void displayConversionRates(int user) override
                {
                    display_conversion_rates(user, {}, names_, display());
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
                    reportInternalError(message, user);
                }

                void reportInventorySearch(std::string_view line) override
                {
                    append(formatInventorySearchDiagnostic(line));
                    tell_user(currentUser());
                }

                void reportFindResult(int matches, std::uint32_t type, std::uint32_t result) override
                {
                    append(formatFindResultDiagnostic(matches, type, result));
                    tell_user(currentUser());
                }

                void reportMissingRoomMonster(std::uint32_t room, std::uint32_t map, std::uint32_t monster,
                                              bool hiddenPass) override
                {
                    if (hiddenPass)
                    {
                        reportInternalError("fc_nomon", currentUser());
                        return;
                    }
                    char message[64]{};
                    std::snprintf(message, sizeof message, "f_nomon %d/%d (%d) ",
                                  static_cast<int>(static_cast<std::int32_t>(room)),
                                  static_cast<int>(static_cast<std::int32_t>(map)),
                                  static_cast<int>(static_cast<std::int32_t>(monster)));
                    reportInternalError(message, currentUser());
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

                std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                               std::int32_t &type, std::uint32_t &auxiliary, std::int32_t &ordinal,
                                               std::uint32_t flags) override
                {
                    std::string mutableQuery(query);
                    std::uint32_t typeBits = static_cast<std::uint32_t>(type);
                    int count = ordinal;
                    const auto result = wccmmud::find_action_target(room, map, mutableQuery.data(), &typeBits,
                                                                    &auxiliary, &count, flags, options_, targeting());
                    type = static_cast<std::int32_t>(typeBits);
                    ordinal = count;
                    return result;
                }

                std::uint32_t find_action_target(std::uint32_t room, std::uint32_t map, const char *query,
                                                 std::int32_t &type, std::uint32_t &auxiliary, std::int32_t &ordinal,
                                                 std::uint32_t flags) override
                {
                    return findActionTarget(room, map, query, type, auxiliary, ordinal, flags);
                }

                const std::uint32_t *getShopItemFromName(const char *query, ShopRecord &shop,
                                                         std::int32_t &count) override
                {
                    const auto *item =
                        get_shop_item_from_name(query, &shop, &count, display(), display(), options_, display());
                    if (!item)
                    {
                        return nullptr;
                    }
                    const auto slot = std::find(std::begin(shop.itemIds), std::end(shop.itemIds), item->number);
                    return slot == std::end(shop.itemIds) ? nullptr : slot;
                }

                void displayItemDescription(std::uint32_t number) override
                {
                    wccmmud::display_item_desc(number, display(), display());
                }

                bool display_item_in_shop(int user, const char *query) override
                {
                    return wccmmud::display_item_in_shop(user, query, display(), display(), display(), *this);
                }

                int matchString(const char *query, const char *const *choices, bool exact) override
                {
                    return match_string(query, choices, exact, display());
                }

                bool display_coin_description(int user, const char *query) override
                {
                    return wccmmud::display_coin_description(user, query, *this, names_);
                }

                void display_user_desc(int user) override
                {
                    auto *player = get_player(user);
                    NativeStatusView backing(*player);
                    renderUserDescriptionRaw(
                        world_.data, backing.view(), nullptr, diagnosticMode(currentUser()), player,
                        [this](std::string_view text, int)
                        {
                            append(text);
                            tell_user(currentUser());
                        },
                        [this, user](std::string_view pending, std::string_view message, int)
                        {
                            append(pending);
                            reportInternalError(message, user);
                        });
                }

                void display_item_desc(std::uint32_t number) override
                {
                    displayItemDescription(number);
                }

                void display_monster_desc(std::uint32_t number) override
                {
                    wccmmud::display_monster_desc(number, world_, world_.content, world_.content, world_.messages,
                                                  *this);
                }

                std::string_view abilityName(std::uint16_t ability) const override
                {
                    return originalAbilityName(ability);
                }

                void reset() override
                {
                    if (sharedMatcher_)
                    {
                        sharedMatcher_->reset();
                    }
                    else
                    {
                        input_.restore();
                    }
                }

                bool matches(std::string_view pattern) override
                {
                    if (sharedMatcher_)
                    {
                        return sharedMatcher_->matches(pattern);
                    }
                    const std::string terminated(pattern);
                    return wildcard_match(terminated.c_str(), input_.input());
                }

                std::uint8_t performMatchedAction(int user, std::string actions) override;
                std::uint8_t performMatchedActionBuffer(int user, char *actions) override;

                CommandTrace *textActionTrace(int user) override
                {
                    return diagnosticMode(user) != 0 ? &textActionTrace_ : nullptr;
                }

                void appendDirectionFormat(std::string_view format, std::string_view direction) override
                {
                    append(importedFormat(format, std::string(direction).c_str()));
                }

                std::uint8_t diagnosticMode(int user) const override
                {
                    return host_.peers.at(user).state->access.diagnosticAt00;
                }

                bool bufferDiagnosticsEnabled() const override
                {
                    return false;
                }

                void displayBufferStatistics() override
                {
                    throw NativeDependencyError("Script exit diagnostics require native buffer statistics");
                }

                void resetMessageBank() override
                {
                } // Standalone host has no WG message-bank stack.

                void moveMonsterForExit(std::uint32_t monster, std::int32_t direction, int user, bool follower) override
                {
                    moveWorldMonster(world_, monster, direction, user, follower, random_, host_, buffer_);
                }

                bool privilegedUser(int user) const override
                {
                    return diagnosticMode(user) != 0;
                }

                std::int32_t maximumHostileLevelDifference() const override
                {
                    return world_.settings.combatRoomPolicy == 2 ? 100 : world_.settings.maximumHostileLevelDifference;
                }

                bool arenaRoomRestrictionsEnabled() const override
                {
                    return world_.deathSettings.arenaRescueEnabled;
                }

                EvilPointState &evilPointState() override
                {
                    return world_.evil;
                }

                EvilEntry *allocateZeroed() override
                {
                    return world_.allocateEvilEntry();
                }

                void release(EvilEntry *node) override
                {
                    world_.releaseEvilEntry(node);
                }

                void updateAllowedWornItems(PlayerRecord &p, int user) override
                {
                    update_allowed_worn_items(p, user, display(), world_.content, world_.content, world_.content,
                                              world_.content, equipment_, display());
                }

                void robUser(int targetUser, char *itemQuery, MultipleOptions &options) override
                {
                    rob_user(targetUser, itemQuery, options, *this);
                }

                void robMonster(std::uint32_t number, std::uint32_t item) override
                {
                    rob_monster(number, item != 0, world_.evil.restrictedLifestyleRules, display(), display(),
                                display());
                }

                void dfaSetBlk(RecordTable table) override
                {
                    world_.dfaSetBlk(table);
                }

                void dfaRstBlk() override
                {
                    world_.dfaRstBlk();
                }

                bool dfaQuery(const void *key, std::size_t bytes, int number, int operation) override
                {
                    return world_.dfaQuery(key, bytes, number, operation);
                }

                bool dfaQueryNextPosition(int operation) override
                {
                    return world_.dfaQueryNextPosition(operation);
                }

                bool dfaStepLock(void *record, std::size_t bytes, int operation, int lock) override
                {
                    return world_.dfaStepLock(record, bytes, operation, lock);
                }

                bool dfaAcqLock(void *record, std::size_t bytes, const void *key, std::size_t keyBytes, int number,
                                int operation, int lock) override
                {
                    return world_.dfaAcqLock(record, bytes, key, keyBytes, number, operation, lock);
                }

                std::uint32_t dfaAbs() override
                {
                    return world_.dfaAbs();
                }

                bool dfaAcqAbsLock(void *record, std::size_t bytes, std::uint32_t position, int key, int lock) override
                {
                    return world_.dfaAcqAbsLock(record, bytes, position, key, lock);
                }

                void dfaGetAbsLock(void *record, std::uint32_t position, int key, int lock) override
                {
                    world_.dfaGetAbsLock(record, position, key, lock);
                }

                bool dfaUpdateDup(const void *record, std::size_t bytes) override
                {
                    return world_.dfaUpdateDup(record, bytes);
                }

                bool dfaInsertDup(const void *record, std::size_t bytes) override
                {
                    return world_.dfaInsertDup(record, bytes);
                }

                bool dfaInsertVariable(const void *record, std::size_t bytes) override
                {
                    return world_.dfaInsertVariable(record, bytes);
                }

                void dfaDelete() override
                {
                    world_.dfaDelete();
                }

                void internal_error(std::string_view message, int user) override
                {
                    reportInternalError(message, user);
                }

                void shocst(std::string_view title, std::string_view message) override
                {
                    world_.shocst(title, message);
                }

                bool move(int user, std::uint32_t direction, int mode)
                {
                    const bool moved =
                        wccmmud::move_user(user, direction, mode, movement_, combatState(), world_.evil.entries,
                                           world_.messages, names_, moveSettings(), moving()) != 0;
                    flush();
                    return moved;
                }

                bool move_user(int user, std::uint32_t direction, int mode) override
                {
                    return move(user, direction, mode);
                }

                bool sneakMove(int user, std::uint32_t direction)
                {
                    return wccmmud::sneak(user, direction, movement_, *this);
                }

                bool dragMove(int user, int dragged, std::uint32_t direction)
                {
                    return wccmmud::drag_user(user, dragged, direction, movement_, *this);
                }

                void exits(int user, std::int32_t number, bool send)
                {
                    auto *player = get_player(user);
                    auto *room = number == 0 || number == -1 ? nullptr : get_room_data(number, player->mapNumber);
                    VisibleExitDisplayContext context{display(), display(), world_.messages, display(), display()};
                    display_visible_exits(user, room, send ? 1 : 0, context);
                }

                void detach(int user)
                {
                    stop_dragging_user(user, display(), display());
                    stopFollowing(user, -1);
                    if (auto *p = get_player(user))
                    {
                        if (p->followingUserAt6AA != -1)
                        {
                            stopFollowing(p->followingUserAt6AA, user);
                        }
                        p->draggedUser = -1;
                        p->flagsAt6F4 &= ~2u;
                    }
                    // Apply native cleanup before the host reuses this terminal slot.
                    // TODO: compare duplicate-head timers: the native helper removes a
                    // matching head once, so one pass is not proof of complete cleanup.
                    for (int other = 0; other < terminalCount(); ++other)
                    {
                        remove_single_timer(user, other, terminalCount(), world_.evil.entries, *this);
                        remove_single_timer(other, user, terminalCount(), world_.evil.entries, *this);
                    }
                }

                std::uint32_t command(PlayerRecord &player, int code)
                {
                    std::uint32_t result = 0;
                    if (code >= 0 && code < 10)
                    {
                        result = cmd_move(&player, code, *this);
                    }
                    else if (code == 0x55)
                    {
                        result = cmd_drag(&player, options_, *this);
                    }
                    else if (code == 0x23)
                    {
                        result = cmd_rob(&player, display(), options_, *this);
                    }
                    else if (code == 0x43)
                    {
                        result = cmd_search(&player, display(), display(), display(), display(), *this);
                    }
                    else if (code == 0x40)
                    {
                        result = cmd_sneak(&player, combatState(), *this, *this);
                    }
                    else if (code == 0x54)
                    {
                        result = cmd_aid(&player, display(), options_, *this);
                    }
                    else if (code == 0x73)
                    {
                        result = cmd_ask(&player, options_, *this);
                    }
                    else if (code == 0x74)
                    {
                        result = cmd_greet(&player, options_, *this);
                    }
                    else if (code == 0x1c)
                    {
                        result = cmd_track(&player, *this);
                    }
                    else if (code == 0x44)
                    {
                        result = cmd_disarm(&player, world_.messages, world_.exits, *this);
                    }
                    else if (code == 0x0e)
                    {
                        const auto changes = moveSettings().roomChange;
                        LookCommandServices services{display(), display(),       targeting(),    display(),
                                                     display(), display(),       display(),      combatState(),
                                                     options_,  world_.messages, world_.content, *this,
                                                     *this,     changes,         *this,          nullptr};
                        result = cmd_look(&player, services);
                    }
                    else
                    {
                        throw NativeDependencyError("Unknown room command binding");
                    }
                    flush();
                    return result;
                }

            private:
                WorldRuntime &world_;
                RandomSource &random_;
                PlayerCommandHost &host_;
                CommandInput input_;
                AutocombatState combat_;
                MovementModeState movement_;
                MultipleOptions options_;
                CurrencyNames names_;
                EquipmentUseState equipment_;
                std::vector<PlayerCreationScratch> loadScratch_;
                std::string localBuffer_, formatted_;
                std::string &buffer_;
                InputMatcher *sharedMatcher_ = nullptr;
                HostCommandTrace textActionTrace_;
                TfsTextReader textFile_;
                bool usedSharedCombat_ = false;
                std::unique_ptr<SpellCombatServices> spellCombat_;
        };

#include "no_target_spell_bindings.hpp"
#include "target_spell_bindings.hpp"
#include "item_use_bindings.hpp"
#include "player_combat_bindings.hpp"
#include "monster_area_bindings.hpp"
#include "monster_target_bindings.hpp"

        // The native action interface returns a text-display result while the room
        // description interface exposes a void callback. Compose their services to
        // retain both native contracts and the same room/output/input context.
        class RoomActionBindings final : public MatchedActionRuntime, public PromptedGameOutput
        {
            public:
                RoomActionBindings(RoomCommandAdapter &room, WorldRuntime &world) : room_(room), world_(world)
                {
                }

                ~RoomActionBindings() override
                {
                    for (const auto &entry : spells_)
                    {
                        auto *spell = entry.first;
                        world_.freeSpellCopy(spell);
                    }
                }

                PlayerRecord *get_player(int user) override
                {
                    return room_.get_player(user);
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                const MonsterRecord *get_monster_data(std::uint32_t n) override
                {
                    return world_.get_monster_data(n);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t n) override
                {
                    return world_.content.get_known_monster_data(n);
                }

                const ItemRecord *get_item_data(std::uint32_t n) override
                {
                    return world_.content.get_item_data(n);
                }

                const SpellRecord *get_spell_data(std::uint32_t n) override
                {
                    return world_.content.get_spell_data(n);
                }

                const RaceRecord *get_race_data(std::uint32_t n) override
                {
                    return world_.content.get_race_data(n);
                }

                const ClassRecord *get_class_data(std::uint32_t n) override
                {
                    return world_.content.get_class_data(n);
                }

                std::int16_t sameto(const char *a, const char *b) override
                {
                    return room_.sameto(a, b);
                }

                std::int16_t sameas(const char *a, const char *b) override
                {
                    return room_.sameas(a, b);
                }

                const char *skpwrd(const char *s) override
                {
                    return room_.skpwrd(s);
                }

                const char *skpwht(const char *s) override
                {
                    return room_.skpwht(s);
                }

                std::int32_t atol(const char *s) override
                {
                    return runtime::borlandAtol32(s);
                }

                std::int32_t genrdn(std::int32_t a, std::int32_t b) override
                {
                    return room_.genrdn(a, b);
                }

                std::int32_t lngrnd(std::int32_t a, std::int32_t b) override
                {
                    return room_.genrdn(a, b);
                }

                void stopFollowing(int user, int follower) override
                {
                    room_.stopFollowing(user, follower);
                }

                void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map) override
                {
                    room_.setPlayerRoom(user, room, map, false);
                }

                int currentUser() const override
                {
                    return room_.currentUser();
                }

                void append(std::string_view text) override
                {
                    room_.append(text);
                }

                void tell_user(int user) override
                {
                    room_.tell_user(user);
                }

                void clrprf() override
                {
                    room_.clrprf();
                }

                void prf_prompt(int user) override
                {
                    room_.prf_prompt(user);
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int first, int second, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    room_.tell_room(map, room, first, second, visibility, blind, prompt, colour);
                }

                void appendNameFormat(std::string_view format, const char *name) override
                {
                    room_.appendNameFormat(format, name);
                }

                void reset() override
                {
                    room_.reset();
                }

                bool matches(std::string_view pattern) override
                {
                    return room_.matches(pattern);
                }

                std::uint8_t performMatchedAction(int user, std::string actions) override
                {
                    return room_.performMatchedAction(user, std::move(actions));
                }

                std::uint8_t performMatchedActionBuffer(int user, char *actions) override
                {
                    return room_.performMatchedActionBuffer(user, actions);
                }

                CommandTrace *textActionTrace(int user) override
                {
                    return room_.textActionTrace(user);
                }

                SpellRecord *allocateSpellData(std::uint32_t number) override
                {
                    auto *result = world_.allocateSpellCopy(number);
                    if (!result)
                    {
                        return nullptr;
                    }
                    try
                    {
                        spells_.emplace(result, true);
                    }
                    catch (...)
                    {
                        world_.freeSpellCopy(result);
                        throw;
                    }
                    return result;
                }

                void releaseSpellData(SpellRecord *&spell) override
                {
                    spells_.erase(spell);
                    world_.freeSpellCopy(spell);
                }

                bool castNoTargetFromAction(SpellRecord *spell, int user, bool item) override
                {
                    return room_.castNoTarget(spell, user, item ? 1 : 0) != 0;
                }

                bool addInventoryItem(int user, std::uint32_t item, std::int32_t uses) override
                {
                    return add_item_to_inventory(user, item, uses, nullptr, room_.display(), world_.content,
                                                 room_.display(), world_, static_cast<ItemChargeRuntime &>(room_),
                                                 room_.display());
                }

                bool removeInventoryItem(int user, std::uint32_t item, std::int32_t &uses) override
                {
                    return room_.removeInventoryItem(user, item, uses);
                }

                int addRoomItem(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden,
                                std::int32_t uses) override
                {
                    return room_.addItemToRoom(room, map, item, hidden, uses);
                }

                bool removeRoomItemSlots(std::uint32_t room, std::uint32_t map, std::uint32_t item) override
                {
                    return remove_item_from_room_slots(room, map, item, room_, world_,
                                                       static_cast<ItemChargeRuntime &>(room_));
                }

                std::uint32_t summonActionMonster(std::uint32_t room, std::uint32_t map, std::uint32_t monster) override
                {
                    return room_.generateMonster(room, map, 0, static_cast<std::int32_t>(monster), 0, 32767, -1, 1,
                                                 true);
                }

                void addQuestExperience(int user, std::uint32_t amount, bool display) override
                {
                    add_quest_exp(user, amount, display, static_cast<MatchedActionRuntime &>(*this), *this);
                }

                std::uint32_t displayLongText(std::uint32_t block, const char *substitution) override
                {
                    return display_LONG_text(block, substitution, world_.content, room_);
                }

                std::uint32_t displayLongTextToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t block,
                                                    const char *substitution) override
                {
                    return display_LONG_text_to_room(room, map, block, substitution, world_.content, room_);
                }

                void performRemoteExitAction(RoomRecord *room, std::uint32_t message, std::int32_t action,
                                             std::int32_t exit) override
                {
                    perform_exit_action(room, message, action, exit, world_.exits, world_.messages, room_);
                }

            private:
                RoomCommandAdapter &room_;
                WorldRuntime &world_;
                std::unordered_map<SpellRecord *, bool> spells_;
        };

        std::uint8_t RoomCommandAdapter::performMatchedAction(int user, std::string actions)
        {
            return performMatchedActionBuffer(user, actions.data());
        }

        std::uint8_t RoomCommandAdapter::performMatchedActionBuffer(int user, char *actions)
        {
            RoomActionBindings bindings(*this, world_);
            MatchedActionSettings settings;
            settings.kidGloves = world_.ini.kidGloves != 0;
            settings.gameMode = world_.settings.combatRoomPolicy;
            return perform_matched_action(user, actions, settings,
                                          {world_.content, world_.messages, equipment_, names_}, bindings);
        }
    } // namespace

    void resolveUserPlayerCombat(WorldRuntime &world, RandomSource &random, AttackCommandState &attack,
                                 PlayerCommandHost &host, int user, int target, bool announce)
    {
        if (!host.autocombat)
        {
            throw NativeDependencyError("Player combat requires shared autocombat state");
        }

        // A scheduler pass can dispatch a different terminal from its initiator.
        struct CurrentUserScope
        {
                PlayerCommandHost &host;
                int previous;

                ~CurrentUserScope()
                {
                    host.currentUser = previous;
                }
        } scope{host, host.currentUser};

        host.currentUser = user;
        RoomCommandAdapter adapter(world, random, host);
        RoomPlayerCombatBindings bindings(adapter, world);
        PlayerCombatResolutionSettings settings;
        settings.combatRoomPolicy = world.settings.combatRoomPolicy;
        settings.arenaCombatExemption = world.deathSettings.arenaRescueEnabled;
        settings.maximumHostileLevelDifference = world.settings.maximumHostileLevelDifference;
        settings.dazeRounds = static_cast<std::uint8_t>(nativeCombatDazeRounds);
        settings.evilEntries = world.evil.entries;
        adapter.boundary(
            [&]
            {
                attack_user_user(user, target, announce, attack, adapter.sharedCastCombat(), settings, bindings);
                adapter.flush();
            });
    }

    std::uint8_t performRoomMatchedAction(WorldRuntime &world, int user, std::string actions, RandomSource &random,
                                          PlayerCommandHost &host, std::string &output, InputMatcher &input)
    {
        RoomCommandAdapter adapter(world, random, host, {}, &output, &input);
        return adapter.boundary([&] { return adapter.performMatchedAction(user, std::move(actions)); });
    }

    std::uint8_t performRoomMatchedActionBuffer(WorldRuntime &world, int user, char *actions, RandomSource &random,
                                                PlayerCommandHost &host, std::string &output, InputMatcher &input)
    {
        RoomCommandAdapter adapter(world, random, host, {}, &output, &input);
        return adapter.boundary([&] { return adapter.performMatchedActionBuffer(user, actions); });
    }

    void executeSharedSysopJailText(WorldRuntime &world, int targetUser, RandomSource &random, PlayerCommandHost &host,
                                    std::string &pendingOutput)
    {
        RoomCommandAdapter adapter(world, random, host, {}, &pendingOutput);
        adapter.boundary(
            [&]
            {
                perform_sysop_text_block(targetUser, world.content, adapter, nullptr);
                adapter.synchronizeCombatFlags();
            });
    }

    std::uint8_t castSharedNoTargetSpell(WorldRuntime &world, int user, const SpellRecord *spell, std::uint8_t mode,
                                         RandomSource &random, PlayerCommandHost &host)
    {
        RoomCommandAdapter adapter(world, random, host);
        return adapter.boundary(
            [&]
            {
                const auto result = adapter.castNoTarget(spell, user, mode);
                adapter.flush();
                return result;
            });
    }

    std::uint8_t castSharedNoTargetSpellWithFrame(WorldRuntime &world, int user, const SpellRecord *spell,
                                                  std::uint8_t mode, NoTargetCastFrameResidue frame,
                                                  RandomSource &random, PlayerCommandHost &host)
    {
        RoomCommandAdapter adapter(world, random, host);
        return adapter.boundary(
            [&]
            {
                const auto result = adapter.castNoTarget(spell, user, mode, frame);
                adapter.flush();
                return result;
            });
    }

    int castSharedUpkeepSpellCopy(WorldRuntime &world, int user, std::uint16_t spell, std::uint8_t mode,
                                  RandomSource &random, PlayerCommandHost &host, std::string &pendingOutput)
    {
        RoomCommandAdapter adapter(world, random, host, {}, &pendingOutput);
        // castNoTarget's own guard synchronizes shared combat on success/error.
        // boundary()/flush() would add a send that the native caller never made.
        adapter.castNoTargetSpellCopy(spell, user, mode);
        return static_cast<int>(adapter.playerDeathResult(user));
    }

    std::uint32_t handleSharedUseCommand(WorldRuntime &world, PlayerRecord &player, std::int32_t code,
                                         const std::string &line, RandomSource &random, PlayerCommandHost &host)
    {
        RoomCommandAdapter adapter(world, random, host, line);
        MailInputScope mailInput(host, adapter.commandInput());
        return adapter.boundary(
            [&]
            {
                const auto result = adapter.useCommand(player, code);
                adapter.flush();
                return result;
            });
    }

    std::uint32_t handleSharedCastCommand(WorldRuntime &world, PlayerRecord &player, std::uint32_t code, int offset,
                                          const std::string &line, RandomSource &random, PlayerCommandHost &host)
    {
        RoomCommandAdapter adapter(world, random, host, line);
        MailInputScope mailInput(host, adapter.commandInput());
        return adapter.boundary(
            [&]
            {
                const auto result = adapter.castCommand(player, code, offset);
                adapter.flush();
                return result;
            });
    }

    std::uint8_t castSharedPlayerTargetSpell(WorldRuntime &world, const SpellRecord *spell, int user, int target,
                                             std::uint8_t mode, std::uint8_t announce, RandomSource &random,
                                             PlayerCommandHost &host)
    {
        RoomCommandAdapter adapter(world, random, host);
        return adapter.boundary(
            [&]
            {
                const auto result = adapter.castPlayerTarget(spell, user, target, mode, announce);
                adapter.flush();
                return result;
            });
    }

    bool castSharedMonsterTargetSpell(WorldRuntime &world, const SpellRecord *spell, int user, std::uint32_t target,
                                      bool mode, RandomSource &random, PlayerCommandHost &host)
    {
        RoomCommandAdapter adapter(world, random, host);
        return adapter.boundary(
            [&]
            {
                const auto result = adapter.castMonsterTarget(spell, user, target, mode);
                adapter.flush();
                return result;
            });
    }

    int castSharedMonsterUserSpell(WorldRuntime &world, MonsterRecord *caster, const KnownMonsterRecord *known,
                                   int profile, int user, PlayerRecord *target, std::uint32_t spell,
                                   RandomSource &random, PlayerCommandHost &host, std::string &output)
    {
        RoomCommandAdapter adapter(world, random, host, {}, &output);
        RoomMonsterTargetBindings bindings(adapter, world);
        return adapter.boundary(
            [&]
            {
                const auto result = monster_cast(caster, known, profile, user, target, spell, bindings);
                adapter.synchronizeCombatFlags();
                return result;
            });
    }

    int castSharedMonsterAreaSpell(WorldRuntime &world, MonsterRecord *caster, const KnownMonsterRecord *known,
                                   int profile, std::uint32_t spell, std::int32_t level, RandomSource &random,
                                   PlayerCommandHost &host, std::string &output)
    {
        RoomCommandAdapter adapter(world, random, host, {}, &output);
        RoomMonsterAreaBindings bindings(adapter, world);
        return adapter.boundary(
            [&]
            {
                const auto result = monster_cast_area(caster, known, profile, spell, level, bindings);
                adapter.synchronizeCombatFlags();
                return result;
            });
    }

    void castRoomSpell(WorldRuntime &w, int user, std::uint16_t spell, RandomSource &r, PlayerCommandHost &h)
    {
        RoomCommandAdapter adapter(w, r, h);
        adapter.boundary(
            [&]
            {
                adapter.roomCastOnUser(user, spell);
                adapter.flush();
            });
    }

    std::uint32_t handleRoomCommand(WorldRuntime &w, PlayerRecord &p, int code, const std::string &line,
                                    RandomSource &r, PlayerCommandHost &h)
    {
        RoomCommandAdapter adapter(w, r, h, line);
        MailInputScope mailInput(h, adapter.commandInput());
        try
        {
            return adapter.command(p, code);
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
    }

    bool moveRoomUser(WorldRuntime &w, int user, std::int32_t direction, int mode, RandomSource &r,
                      PlayerCommandHost &h)
    {
        RoomCommandAdapter adapter(w, r, h);
        return adapter.boundary([&] { return adapter.move(user, static_cast<std::uint32_t>(direction), mode); });
    }

    bool sneakRoomUser(WorldRuntime &w, int user, std::int32_t direction, RandomSource &r, PlayerCommandHost &h)
    {
        RoomCommandAdapter adapter(w, r, h);
        return adapter.boundary([&] { return adapter.sneakMove(user, static_cast<std::uint32_t>(direction)); });
    }

    bool dragRoomUser(WorldRuntime &w, int user, int dragged, std::int32_t direction, RandomSource &r,
                      PlayerCommandHost &h)
    {
        RoomCommandAdapter adapter(w, r, h);
        return adapter.boundary([&] { return adapter.dragMove(user, dragged, static_cast<std::uint32_t>(direction)); });
    }

    void displayRoomUser(WorldRuntime &w, int user, std::uint8_t longer, RandomSource &r, PlayerCommandHost &h)
    {
        RoomCommandAdapter adapter(w, r, h);
        adapter.boundary(
            [&]
            {
                adapter.displayRoomDescription(user, longer, 0, -1);
                adapter.flush();
            });
    }

    void displayRoomExits(WorldRuntime &w, int user, std::int32_t room, bool send, RandomSource &r,
                          PlayerCommandHost &h)
    {
        RoomCommandAdapter adapter(w, r, h);
        adapter.boundary(
            [&]
            {
                adapter.exits(user, room, send);
                adapter.flush();
            });
    }

    void detachRoomUser(WorldRuntime &w, int user, RandomSource &r, PlayerCommandHost &h)
    {
        RoomCommandAdapter adapter(w, r, h);
        adapter.detach(user);
        adapter.flush();
    }

    void stopSharedFollowing(WorldRuntime &w, int leader, int follower, RandomSource &r, PlayerCommandHost &h)
    {
        RoomCommandAdapter adapter(w, r, h);
        adapter.boundary(
            [&]
            {
                adapter.stopFollowing(leader, follower);
                adapter.flush();
            });
    }

    void setSharedPlayerRoom(WorldRuntime &w, int user, std::uint32_t room, std::uint32_t map, std::uint8_t skip,
                             RandomSource &r, PlayerCommandHost &h)
    {
        RoomCommandAdapter adapter(w, r, h);
        adapter.boundary(
            [&]
            {
                adapter.setPlayerRoom(user, room, map, skip != 0);
                adapter.flush();
            });
    }

    bool performSharedSpecialCommand(WorldRuntime &world, int user, std::uint32_t block, const std::string &line,
                                     RandomSource &random, PlayerCommandHost &host, std::string &pendingOutput)
    {
        RoomCommandAdapter adapter(world, random, host, line, &pendingOutput);
        MailInputScope mailInput(host, adapter.commandInput());
        return adapter.boundary([&]
                                { return perform_special_command(user, block, world.content, adapter, adapter) != 0; });
    }

    std::int16_t loadSharedPlayer(WorldRuntime &world, int user, RandomSource &random, PlayerCommandHost &host)
    {
        struct CurrentUserScope
        {
                PlayerCommandHost &host;
                int previous;

                ~CurrentUserScope()
                {
                    host.currentUser = previous;
                }
        } scope{host, host.currentUser};

        host.currentUser = user;
        RoomCommandAdapter adapter(world, random, host);
        // Account authentication belongs to this standalone host. It provides an
        // empty game input here rather than exposing its password to native mail.
        MailInputScope mailInput(host, adapter.commandInput());
        return adapter.boundary([&] { return adapter.loadPlayer(user); });
    }
} // namespace wccmmud::runtime
