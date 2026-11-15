#include "combat_command_runtime.hpp"
#include "target_search_diagnostics.hpp"
#include "combat_resolution_runtime.hpp"
#include "room_command_runtime.hpp"
#include <memory>

#include "action_target_methods.hpp"
#include "command_input.hpp"
#include "combat_command_methods.hpp"
#include "combat_status_methods.hpp"
#include "long_text_methods.hpp"
#include "misc_methods.hpp"
#include "main_command_parser.hpp"
#include "monster_runtime.hpp"
#include "native_dependency.hpp"
#include "mail_runtime.hpp"
#include "runtime_helpers.hpp"
#include "related_methods.hpp"
#include "topten_methods.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <unordered_map>

namespace wccmmud::runtime
{
    namespace
    {
        class CombatCommandAdapter final : public AnyAttackRuntime,
                                           public BackstabCommandRuntime,
                                           public SmashCommandRuntime,
                                           public BashCommandRuntime,
                                           public ActionTargetRuntime,
                                           public AutocombatDisplayRuntime,
                                           public LongTextRuntime,
                                           public LongTextOutput,
                                           public TerminalEcho
        {
            public:
                CombatCommandAdapter(WorldRuntime &world, const std::string &line, RandomSource &random, bool &fighting,
                                     AttackCommandState &attack, PlayerCommandHost &host, std::string *output = nullptr)
                    : world_(world), localInput_(line), input_(host.mailInput ? *host.mailInput : localInput_),
                      random_(random), fighting_(fighting), attack_(attack), host_(host),
                      idleCombat_(host.peers.size()), buffer_(output ? *output : localBuffer_)
                {
                }

                ~CombatCommandAdapter() override
                {
                    for (const auto &entry : spellCopies_)
                    {
                        auto *spell = entry.first;
                        world_.freeSpellCopy(spell);
                    }
                }

                AnyAttackRuntime &attacking()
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

                void finish(bool synchronizeCombat = false, bool flushOutput = true)
                {
                    if ((enteredSharedAttack_ || synchronizeCombat) && host_.autocombat)
                    {
                        for (int user = 0; user < terminalCount(); ++user)
                        {
                            if (host_.peers[user].attack && is_inside_autocombat(user, *host_.autocombat))
                            {
                                host_.peers[user].attack->setBoth(host_.autocombat->users[user].attackType);
                            }
                            if (host_.peers[user].fighting)
                            {
                                *host_.peers[user].fighting = is_inside_autocombat(user, *host_.autocombat);
                            }
                        }
                        fighting_ = is_inside_autocombat(currentUser(), *host_.autocombat);
                    }
                    if (flushOutput)
                    {
                        flush();
                    }
                }

                int argumentCount() const override
                {
                    return input_.count();
                }

                const char *argument(int index) const override
                {
                    return index < 0 ? "" : input_.argument(static_cast<std::size_t>(index));
                }

                void rstrin() override
                {
                    input_.restore();
                }

                std::uint32_t parseCommand(std::int32_t &code, const char *token) override
                {
                    std::string padded(token ? token : "");
                    padded.resize(std::max<std::size_t>(16, padded.size() + 1), '\0');
                    return parse_command(code, padded.c_str());
                }

                bool isInsideAutocombat(int user) const override
                {
                    return host_.autocombat && is_inside_autocombat(user, *host_.autocombat);
                }

                void displayAutocombatBroken(int user, bool announce) override
                {
                    display_autocombat_broken(user, announce);
                }

                void killAutocombat(int user, bool clampEnergy) override
                {
                    if (!host_.autocombat)
                    {
                        throw NativeDependencyError("BASH requires native autocombat state");
                    }
                    enteredSharedAttack_ = true;
                    kill_autocombat(user, clampEnergy, *host_.autocombat, attacking());
                }

                void restartAutocombat(int user, std::uint8_t mode) override
                {
                    if (!host_.autocombat)
                    {
                        throw NativeDependencyError("BASH requires native autocombat state");
                    }
                    enteredSharedAttack_ = true;
                    restart_autocombat(user, mode, *host_.autocombat, attacking(), attacking(), attacking(),
                                       attacking(), *this);
                }

                void addDelay(int user, std::uint8_t amount) override
                {
                    add_delay(user, amount, static_cast<AnyAttackRuntime &>(*this), *this);
                }

                void setEcho(int user, bool enabled) override
                {
                    if (user < 0 || user >= terminalCount())
                    {
                        return;
                    }
                    auto *state = host_.peers[static_cast<std::size_t>(user)].state;
                    if (state)
                    {
                        state->echo = enabled;
                    }
                }

                void scheduleBackgroundExitUpdate(std::int32_t seconds) override
                {
                    world_.exitDeadlines.push_back(world_.elapsedMilliseconds +
                                                   static_cast<std::uint64_t>(std::max(0, seconds)) * 1000);
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t second) override
                {
                    return random_.genrdn(first, second);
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

                const MonsterRecord *get_monster_data(std::uint32_t number) override
                {
                    return world_.get_monster_data(number);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                {
                    return world_.content.get_known_monster_data(number);
                }

                void update_dynamic_stats(PlayerRecord *player) override
                {
                    wccmmud::update_dynamic_stats(player, world_.content, world_.content, world_.content,
                                                  world_.content);
                }

                bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *player) override
                {
                    return user_has_ability(ability, user, player, attacking(), world_.content, world_.content,
                                            world_.content, world_.content);
                }

                std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                                    std::uint32_t secondary, std::int32_t *value) override
                {
                    return wccmmud::get_user_ability_value(ability, user, player, secondary, value, attacking(),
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

                bool searchDiagnosticsEnabled(int user) const override
                {
                    return diagnosticMode(user) != 0;
                }

                void reportMissingInventoryItem(int user, std::uint32_t item) override
                {
                    char message[64]{};
                    std::snprintf(message, sizeof message, "find_item: Item not found: %d",
                                  static_cast<int>(static_cast<std::int32_t>(item)));
                    reportInternalError(user, message);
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
                        reportInternalError(currentUser(), "fc_nomon");
                        return;
                    }
                    char message[64]{};
                    std::snprintf(message, sizeof message, "f_nomon %d/%d (%d) ",
                                  static_cast<int>(static_cast<std::int32_t>(room)),
                                  static_cast<int>(static_cast<std::int32_t>(map)),
                                  static_cast<int>(static_cast<std::int32_t>(monster)));
                    reportInternalError(currentUser(), message);
                }

                std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                               std::int32_t &type, std::uint32_t &auxiliary, std::int32_t &ordinal,
                                               std::uint32_t flags) override
                {
                    std::string mutableQuery(query);
                    auto typeBits = static_cast<std::uint32_t>(type);
                    int count = ordinal;
                    const auto result = find_action_target(room, map, mutableQuery.data(), &typeBits, &auxiliary,
                                                           &count, flags, options_, targeting());
                    type = static_cast<std::int32_t>(typeBits);
                    ordinal = count;
                    return result;
                }

                bool displayProtectedReason(const PlayerRecord &player) override
                {
                    return display_protected_reason(&player, attacking(), *this);
                }

                void displayLongText(std::uint32_t block, const char *suffix) override
                {
                    display_LONG_text(block, suffix, world_.content, *this);
                }

                void configurePagination(int user, int first, int second, int third, std::string_view prompt) override
                {
                    host_.peers.at(user).state->pagination = {first, second, third, std::string(prompt)};
                }

                void setTerminalTextSwitch(int user, int value) override
                {
                    host_.peers.at(user).state->terminalTextSwitch = value;
                }

                void appendFormattedLongText(std::string_view format, const char *suffix) override
                {
                    const std::string terminated(format);
                    const int length = std::snprintf(nullptr, 0, terminated.c_str(), suffix);
                    if (length < 0)
                    {
                        throw NativeDependencyError("Combat protected text formatting failed");
                    }
                    std::vector<char> bytes(static_cast<std::size_t>(length) + 1);
                    std::snprintf(bytes.data(), bytes.size(), terminated.c_str(), suffix);
                    append({bytes.data(), static_cast<std::size_t>(length)});
                }

                void appendNameFormat(std::string_view format, const char *name) override
                {
                    appendFormattedLongText(format, name);
                }

                char lastOutputByte() const override
                {
                    return buffer_.empty() ? '\0' : buffer_.back();
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int excluded, int secondExcluded, int,
                               std::uint8_t, std::uint8_t, std::uint8_t) override
                {
                    for (int user = 0; user < terminalCount(); ++user)
                    {
                        const auto *player = get_player(user);
                        if (player && is_active_game_user(user, attacking()) && user != excluded &&
                            user != secondExcluded && player->mapNumber == map && player->roomNumber == room)
                        {
                            host_.emit(user, buffer_);
                        }
                    }
                    buffer_.clear();
                }

                int maximumTerminalNumber() const override
                {
                    return terminalCount();
                }

                void updateTopList(int user) override
                {
                    if (!host_.rankings)
                    {
                        throw NativeDependencyError("Combat-off display requires the shared top list");
                    }
                    update_top_list(user, *host_.rankings, attacking());
                }

                void prf_prompt(int user) override
                {
                    append(host_.prompt(user));
                }

                void display_autocombat_broken(int user, bool announce) override
                {
                    wccmmud::display_autocombat_broken(user, announce, attacking(), *this);
                }

                bool diagnosticsEnabled() const override
                {
                    return false;
                }

                std::uint8_t diagnosticMode(int user) const override
                {
                    return host_.peers.at(user).state->access.diagnosticAt00;
                }

                void curusr(int user) override
                {
                    if (user != currentUser())
                    {
                        throw NativeDependencyError("Combat diagnostic terminal switching is unavailable");
                    }
                }

                void clear_statistics() override
                {
                }

                void display_buffer_statistics() override
                {
                }

                SpellRecord *alloc_get_spell_data(std::uint32_t number) override
                {
                    auto *result = world_.allocateSpellCopy(number);
                    if (!result)
                    {
                        return nullptr;
                    }
                    try
                    {
                        spellCopies_.emplace(result, true);
                    }
                    catch (...)
                    {
                        world_.freeSpellCopy(result);
                        throw;
                    }
                    return result;
                }

                void free_spell_data(SpellRecord *&spell) override
                {
                    spellCopies_.erase(spell);
                    world_.freeSpellCopy(spell);
                }

                void attack_user_user(int user, int target, bool announce) override
                {
                    enteredSharedAttack_ = true;
                    auto *state = user >= 0 && user < terminalCount() ? host_.peers[user].attack : nullptr;
                    flush();
                    resolveUserPlayerCombat(world_, random_, state ? *state : attack_, host_, user, target, announce);
                }

                void attack_user_monster(int user, std::uint32_t monster) override
                {
                    enteredSharedAttack_ = true;
                    auto *state = user >= 0 && user < terminalCount() ? host_.peers[user].attack : nullptr;
                    resolveUserMonsterCombat(world_, random_, state ? *state : attack_, host_, user, monster);
                }

                void cast_user_target(SpellRecord *spell, int user, int target, bool mode, bool announce) override
                {
                    enteredSharedAttack_ = true;
                    flush();
                    castSharedPlayerTargetSpell(world_, spell, user, target, mode ? 1 : 0, announce ? 1 : 0, random_,
                                                host_);
                }

                void cast_monster_target(SpellRecord *spell, int user, std::uint32_t target, bool mode) override
                {
                    enteredSharedAttack_ = true;
                    flush();
                    castSharedMonsterTargetSpell(world_, spell, user, target, mode, random_, host_);
                }

                void cast_no_target(SpellRecord *spell, int user, bool mode) override
                {
                    enteredSharedAttack_ = true;
                    flush();
                    castSharedNoTargetSpell(world_, user, spell, mode ? 1 : 0, random_, host_);
                }

                std::uint32_t cmdAnyAttack(PlayerRecord &player, const char *) override
                {
                    // A Boolean cannot recover the native target, saved attack profile,
                    // queue order, or resumption flags. Cold targeted lookup does not read
                    // saved targets, so a known-idle queue can serve that limited branch.
                    AutocombatState *combat = host_.autocombat;
                    if (!combat)
                    {
                        if (argumentCount() < 2)
                        {
                            throw NativeDependencyError(
                                "Attack resumption requires persistent native saved-target and autocombat state");
                        }
                        for (const auto &peer : host_.peers)
                        {
                            if (peer.fighting && *peer.fighting)
                            {
                                throw NativeDependencyError(
                                    "Attack interruption requires the shared native autocombat queue");
                            }
                        }
                        if (fighting_)
                        {
                            throw NativeDependencyError(
                                "Attack interruption requires the shared native autocombat queue");
                        }
                        combat = &idleCombat_;
                    }
                    if (combat->users.size() < host_.peers.size())
                    {
                        throw NativeDependencyError(
                            "Native autocombat state does not contain every stable terminal slot");
                    }
                    enteredSharedAttack_ = true;
                    combat->attackTypeAtE0 = attack_.attackTypeAt4877E0;
                    combat->attackTypeAtE4 = attack_.attackTypeAt4877E4;
                    return cmd_any_attack(&player, attack_, *combat, options_, world_.settings.combatRoomPolicy,
                                          attacking());
                }

                std::uint32_t command(PlayerRecord &player, int code)
                {
                    switch (code)
                    {
                    case 0x0b:
                        return cmd_attack(&player, nullptr, attack_, static_cast<BackstabCommandRuntime &>(*this));
                    case 0x1d:
                        return cmd_tame(&player, static_cast<std::uint32_t>(code));
                    case 0x1e:
                        return cmd_mesmerize(&player);
                    case 0x3c:
                        return cmd_smash(&player, nullptr, attack_, *this);
                    case 0x3d:
                        return cmd_killblow(&player, static_cast<std::uint32_t>(code));
                    case 0x3e:
                        return cmd_backstab(&player, nullptr, attack_, world_.content, *this);
                    case 0x58:
                        return cmd_bash(&player, nullptr, attack_, world_.exits,
                                        static_cast<BashCommandRuntime &>(*this));
                    case 0x3f:
                        return cmd_guard(&player);
                    case 0x5a:
                        return cmd_kick(&player, nullptr, attack_, static_cast<BackstabCommandRuntime &>(*this));
                    case 0x61:
                        return cmd_punch(&player, nullptr, attack_, static_cast<BackstabCommandRuntime &>(*this));
                    case 0x69:
                        return cmd_jumpkick(&player, nullptr, attack_, static_cast<BackstabCommandRuntime &>(*this));
                    default:
                        throw NativeDependencyError("Unknown native combat command binding");
                    }
                }

            private:
                void reportInternalError(int user, const char *message)
                {
                    MailInputScope mailInput(host_, input_);
                    reportNativeInternalError(world_, user, message, host_, buffer_);
                }

                WorldRuntime &world_;
                CommandInput localInput_;
                CommandInput &input_;
                RandomSource &random_;
                bool &fighting_;
                AttackCommandState &attack_;
                PlayerCommandHost &host_;
                AutocombatState idleCombat_;
                MultipleOptions options_;
                std::string localBuffer_;
                std::string &buffer_;
                bool enteredSharedAttack_ = false;
                std::unordered_map<SpellRecord *, bool> spellCopies_;
        };
    } // namespace

    std::uint32_t handleCombatCommand(WorldRuntime &world, PlayerRecord &player, int code, const std::string &line,
                                      RandomSource &random, bool &fighting, AttackCommandState &attack,
                                      PlayerCommandHost &host)
    {
        CombatCommandAdapter adapter(world, line, random, fighting, attack, host);
        try
        {
            const auto result = adapter.command(player, code);
            adapter.finish();
            return result;
        }
        catch (const NativeDependencyError &)
        {
            adapter.finish();
            throw;
        }
    }

    namespace
    {
        // Composition reuses the command combat and monster adapters. Only service
        // forwarding lives here; background_energy owns ordering, flags and rescheduling.
        class EnergyBridge final : public EnergyBackgroundRuntime
        {
            public:
                EnergyBridge(WorldRuntime &world, CombatCommandAdapter &combat, MonsterAggressionRuntime &monsters,
                             PlayerCommandHost &host)
                    : world_(world), combat_(combat), monsters_(monsters), host_(host)
                {
                }

                int currentUser() const override
                {
                    return combat_.currentUser();
                }

                int terminalCount() const override
                {
                    return monsters_.terminalCount();
                }

                HostUserView usroff(int user) override
                {
                    return monsters_.usroff(user);
                }

                std::int32_t gameModule() const override
                {
                    return monsters_.gameModule();
                }

                std::uint8_t runtimeState(int user) const override
                {
                    return monsters_.runtimeState(user);
                }

                PlayerRecord *get_player(int user) override
                {
                    return monsters_.get_player(user);
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return monsters_.get_room_data(room, map);
                }

                const MonsterRecord *get_monster_data(std::uint32_t id) override
                {
                    return monsters_.get_monster_data(id);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t id) override
                {
                    return monsters_.get_known_monster_data(id);
                }

                const SpellRecord *get_spell_data(std::uint32_t id) override
                {
                    return monsters_.get_spell_data(id);
                }

                const ItemRecord *get_item_data(std::uint32_t id) override
                {
                    return monsters_.get_item_data(id);
                }

                MonsterRecord *getMonsterForUpdate(std::uint32_t id) override
                {
                    return monsters_.getMonsterForUpdate(id);
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t second) override
                {
                    return monsters_.genrdn(first, second);
                }

                int findUserByName(std::string_view name, bool exact) override
                {
                    return monsters_.findUserByName(name, exact);
                }

                bool checkMonsterConfusion(MonsterRecord &monster) override
                {
                    return monsters_.checkMonsterConfusion(monster);
                }

                void moveMonster(std::uint32_t id, int direction, int user, bool option) override
                {
                    monsters_.moveMonster(id, direction, user, option);
                }

                void attackMonsterUser(std::uint32_t id, int user) override
                {
                    monsters_.attackMonsterUser(id, user);
                }

                void attackMonsterMonster(std::uint32_t first, std::uint32_t second) override
                {
                    monsters_.attackMonsterMonster(first, second);
                }

                void checkpointPhase(int phase) override
                {
                    updateNativeDiagnosticPhase(world_, phase, currentUser());
                }

                void validateAutoCombat(int user) override
                {
                    auto &attack = combat_.attacking();
                    validate_auto_combat(user, *host_.autocombat, attack, attack, combat_);
                }

                void append(std::string_view text) override
                {
                    combat_.append(text);
                }

                void tell_user(int user) override
                {
                    combat_.tell_user(user);
                }

                void display_autocombat_broken(int user, bool announce) override
                {
                    combat_.display_autocombat_broken(user, announce);
                }

                bool diagnosticsEnabled() const override
                {
                    return combat_.diagnosticsEnabled();
                }

                std::uint8_t diagnosticMode(int user) const override
                {
                    return combat_.diagnosticMode(user);
                }

                void curusr(int user) override
                {
                    combat_.curusr(user);
                }

                void clear_statistics() override
                {
                    combat_.clear_statistics();
                }

                void display_buffer_statistics() override
                {
                    combat_.display_buffer_statistics();
                }

                SpellRecord *alloc_get_spell_data(std::uint32_t id) override
                {
                    return combat_.alloc_get_spell_data(id);
                }

                void free_spell_data(SpellRecord *&spell) override
                {
                    combat_.free_spell_data(spell);
                }

                void attack_user_user(int user, int target, bool announce) override
                {
                    combat_.attack_user_user(user, target, announce);
                }

                void attack_user_monster(int user, std::uint32_t target) override
                {
                    combat_.attack_user_monster(user, target);
                }

                void cast_user_target(SpellRecord *spell, int user, int target, bool mode, bool announce) override
                {
                    combat_.cast_user_target(spell, user, target, mode, announce);
                }

                void cast_monster_target(SpellRecord *spell, int user, std::uint32_t target, bool mode) override
                {
                    combat_.cast_monster_target(spell, user, target, mode);
                }

                void cast_no_target(SpellRecord *spell, int user, bool mode) override
                {
                    combat_.cast_no_target(spell, user, mode);
                }

            private:
                WorldRuntime &world_;
                CombatCommandAdapter &combat_;
                MonsterAggressionRuntime &monsters_;
                PlayerCommandHost &host_;
        };
    } // namespace

    void runWorldEnergyCallback(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                const std::vector<std::uint8_t> &shuffledUsers, const std::int32_t &delay,
                                KickCallback self, KickQueue &kicks, std::string &output)
    {
        if (!host.autocombat)
        {
            throw NativeDependencyError("Energy callback requires shared native combat state");
        }
        // An empty terminal still allows cached-monster energy and the native RNG
        // branch. These inert command references are never gameplay participants.
        bool idleFighting = false;
        AttackCommandState idleAttack;
        auto *current = host.currentUser >= 0 && host.currentUser < static_cast<int>(host.peers.size())
                            ? &host.peers[host.currentUser]
                            : nullptr;
        auto &fighting = current && current->fighting ? *current->fighting : idleFighting;
        auto &attack = current && current->attack ? *current->attack : idleAttack;
        CombatCommandAdapter commands(world, {}, random, fighting, attack, host, &output);
        auto monsters = makeWorldMonsterAggressionRuntime(world, random, host, output);
        EnergyBridge runtime(world, commands, *monsters, host);
        try
        {
            background_energy(delay, self, kicks, world.monsterCache, *host.autocombat, shuffledUsers, runtime, runtime,
                              random, runtime);
            commands.finish(true, false);
        }
        catch (...)
        {
            host.autocombat->processing = false;
            commands.finish(true, false);
            throw;
        }
    }

    // Single-pass entry used by the current aggregate host clock. Full native
    // scheduling will supply a persistent queue to runWorldEnergyCallback directly.
    void tickNativeCombat(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                          std::vector<std::uint8_t> &shuffledUsers)
    {
        if (shuffledUsers.size() != host.peers.size())
        {
            shuffle_mappings(static_cast<int>(host.peers.size()), shuffledUsers, random);
        }
        KickQueue pending;
        const std::int32_t delay = static_cast<std::int32_t>(world.settings.energySeconds);
        std::string output;
        runWorldEnergyCallback(world, random, host, shuffledUsers, delay, nullptr, pending, output);
        if (!output.empty())
        {
            host.emit(host.currentUser, output);
        }
    }
} // namespace wccmmud::runtime
