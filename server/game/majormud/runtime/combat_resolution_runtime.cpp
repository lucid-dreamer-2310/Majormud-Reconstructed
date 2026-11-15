#include "combat_resolution_runtime.hpp"
#include "original_ability_names.hpp"

#include "combat_resolution_methods.hpp"
#include "combat_status_methods.hpp"
#include "equipment_methods.hpp"
#include "item_trail_methods.hpp"
#include "long_text_methods.hpp"
#include "monster_methods.hpp"
#include "monster_runtime.hpp"
#include "room_command_runtime.hpp"
#include "player_methods.hpp"
#include "action_helpers.hpp"
#include "monster_target_cast_methods.hpp"
#include "native_dependency.hpp"
#include "spell_effect_methods.hpp"
#include "support_methods.hpp"
#include "topten_methods.hpp"
#include "quarter4_command_runtime.hpp"
#include "lifecycle_command_runtime.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <ctime>
#include <vector>

namespace wccmmud::runtime
{
    namespace
    {
        constexpr std::string_view kExperienceClearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";

        std::string signedDwordDecimal(std::uint32_t value)
        {
            static_assert(sizeof(value) == sizeof(std::int32_t));
            std::int32_t signedValue{};
            std::memcpy(&signedValue, &value, sizeof(signedValue));
            return std::to_string(signedValue);
        }

        class MonsterCombatAdapter final : public UserMonsterCombatResolutionRuntime,
                                           public UseMonsterTargetRuntime,
                                           public PlayerMonsterCastRuntime,
                                           public SpellCombatServices
        {
            public:
                MonsterCombatAdapter(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                     std::string *sharedOutput = nullptr)
                    : world_(world), random_(random), host_(host), buffer_(sharedOutput ? *sharedOutput : localBuffer_)
                {
                }

                ~MonsterCombatAdapter() override
                {
                    for (const auto &entry : spells_)
                    {
                        auto *spell = entry.first;
                        world_.freeSpellCopy(spell);
                    }
                    for (const auto number : retiredMonsters_)
                    {
                        world_.eraseActiveMonster(number);
                    }
                }

                void finish()
                {
                    if (!buffer_.empty())
                    {
                        tell_user(host_.currentUser);
                    }
                    for (const auto number : retiredMonsters_)
                    {
                        world_.eraseActiveMonster(number);
                    }
                    retiredMonsters_.clear();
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
                    if (user < 0 || user >= terminalCount() || !host_.peers[user].state)
                    {
                        return {};
                    }
                    return {0, 1, host_.peers[user].state->host.substateAt1C};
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
                    return user >= 0 && user < terminalCount() ? host_.peers[user].player : nullptr;
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                const MonsterRecord *get_monster_data(std::uint32_t number) override
                {
                    if (retiredMonsters_.count(number))
                    {
                        return nullptr;
                    }
                    return world_.get_monster_data(number);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                {
                    return world_.get_known_monster_data(number);
                }

                MonsterRecord *getMonsterForUpdate(std::uint32_t number) override
                {
                    if (retiredMonsters_.count(number))
                    {
                        return nullptr;
                    }
                    return world_.activeMonsterForUpdate(number);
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

                const ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return world_.content.get_item_data(number);
                }

                ItemRecord *getItemForUpdate(std::uint32_t number) override
                {
                    return const_cast<ItemRecord *>(world_.content.get_item_data(number));
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t second) override
                {
                    return random_.genrdn(first, second);
                }

                std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                                    std::uint32_t secondary, std::int32_t *value) override
                {
                    return wccmmud::get_user_ability_value(
                        ability, user, player, secondary, value, static_cast<FighterConstructionRuntime &>(*this),
                        world_.content, world_.content, world_.content, world_.content);
                }

                MessageRecord *getMessageData(std::uint32_t number) override
                {
                    return world_.messages.get_message_data(number);
                }

                std::int32_t combatRatingPenalty() const override
                {
                    return nativeCombatRatingPenalty;
                }

                void shocst(std::string_view title, std::string_view message) override
                {
                    world_.shocst(title, message);
                }

                void internalError(std::string_view message, int user) override
                {
                    world_.internal_error(message, user);
                }

                void displayLongText(std::uint32_t block, const char *suffix) override
                {
                    class LongTextBridge final : public LongTextRuntime
                    {
                        public:
                            LongTextBridge(MonsterCombatAdapter &parent) : parent_(parent)
                            {
                            }

                            int currentUser() const override
                            {
                                return parent_.currentUser();
                            }

                            void append(std::string_view value) override
                            {
                                parent_.append(value);
                            }

                            void tell_user(int user) override
                            {
                                parent_.tell_user(user);
                            }

                            void clrprf() override
                            {
                                parent_.clrprf();
                            }

                            void tell_room(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d,
                                           std::uint8_t e, std::uint8_t f) override
                            {
                                parent_.tell_room(map, room, a, b, c, d, e, f);
                            }

                            void configurePagination(int user, int first, int second, int third,
                                                     std::string_view prompt) override
                            {
                                auto &state = *parent_.host_.peers.at(user).state;
                                state.pagination = {first, second, third, std::string(prompt)};
                            }

                            void setTerminalTextSwitch(int user, int value) override
                            {
                                parent_.host_.peers.at(user).state->terminalTextSwitch = value;
                            }

                            void appendFormattedLongText(std::string_view format, const char *substitution) override
                            {
                                parent_.appendItemFormat(format, substitution);
                            }

                            char lastOutputByte() const override
                            {
                                return parent_.buffer_.empty() ? '\0' : parent_.buffer_.back();
                            }

                        private:
                            MonsterCombatAdapter &parent_;
                    } bridge(*this);

                    display_LONG_text(block, suffix, world_.content, bridge);
                }

                std::uint8_t diagnosticMode(int user) const override
                {
                    return host_.peers.at(user).state->access.diagnosticAt00;
                }

                bool diagnosticsEnabled(int user) const override
                {
                    return diagnosticMode(user) != 0;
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

                void tell_room(std::uint32_t map, std::uint32_t room, int excluded, int secondExcluded, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    broadcastQuarter4Room(world_, buffer_, map, room, excluded, secondExcluded, visibility, blind,
                                          prompt, colour, host_);
                    buffer_.clear();
                }

                void prfPrompt(int user) override
                {
                    append(host_.prompt(user));
                }

                void displayAutocombatBroken(int user, bool announce) override
                {
                    class DisplayBridge final : public AutocombatDisplayRuntime
                    {
                        public:
                            DisplayBridge(MonsterCombatAdapter &parent) : parent_(parent)
                            {
                            }

                            int currentUser() const override
                            {
                                return parent_.currentUser();
                            }

                            void append(std::string_view value) override
                            {
                                parent_.append(value);
                            }

                            void appendNameFormat(std::string_view format, const char *name) override
                            {
                                parent_.appendItemFormat(format, name);
                            }

                            void tell_user(int target) override
                            {
                                parent_.tell_user(target);
                            }

                            void clrprf() override
                            {
                                parent_.clrprf();
                            }

                            void tell_room(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d,
                                           std::uint8_t e, std::uint8_t f) override
                            {
                                parent_.tell_room(map, room, a, b, c, d, e, f);
                            }

                            int maximumTerminalNumber() const override
                            {
                                return parent_.terminalCount();
                            }

                            void updateTopList(int target) override
                            {
                                if (!parent_.host_.rankings)
                                {
                                    return;
                                }
                                update_top_list(
                                    target, *parent_.host_.rankings,
                                    static_cast<PlayerRecords &>(static_cast<FighterConstructionRuntime &>(parent_)));
                            }

                            void prf_prompt(int target) override
                            {
                                parent_.prfPrompt(target);
                            }

                        private:
                            MonsterCombatAdapter &parent_;
                    } display(*this);

                    display_autocombat_broken(
                        user, announce, static_cast<PlayerRecords &>(static_cast<FighterConstructionRuntime &>(*this)),
                        display);
                }

                void slowUpdateMonster(MonsterRecord &monster) override
                {
                    const auto stamp = static_cast<std::uint32_t>(
                        world_.slowMilliseconds ? world_.elapsedMilliseconds / world_.slowMilliseconds : 0);
                    slow_update_monster(&monster, stamp, world_);
                }

                std::int16_t sameText(const char *first, const char *second) override
                {
                    return world_.sameas(first, second);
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

                std::uint8_t addEvilPoints(int user, int otherUser, std::int32_t points, std::uint8_t timer,
                                           std::uint8_t mode) override
                {
                    class EvilBridge final : public EvilPointRuntime
                    {
                        public:
                            EvilBridge(MonsterCombatAdapter &parent) : parent_(parent)
                            {
                            }

                            PlayerRecord *get_player(int user) override
                            {
                                return parent_.get_player(user);
                            }

                            int currentUser() const override
                            {
                                return parent_.currentUser();
                            }

                            void append(std::string_view text) override
                            {
                                parent_.append(text);
                            }

                            void tell_user(int user) override
                            {
                                parent_.tell_user(user);
                            }

                            void clrprf() override
                            {
                                parent_.clrprf();
                            }

                            EvilEntry *allocateZeroed() override
                            {
                                return parent_.world_.allocateEvilEntry();
                            }

                            void release(EvilEntry *node) override
                            {
                                parent_.world_.releaseEvilEntry(node);
                            }

                            void updateAllowedWornItems(PlayerRecord &player, int user) override
                            {
                                update_allowed_worn_items(player, user, *this, parent_.world_.content,
                                                          parent_.world_.content, parent_.world_.content,
                                                          parent_.world_.content, parent_.equipment_, *this);
                            }

                        private:
                            MonsterCombatAdapter &parent_;
                    } bridge(*this);

                    world_.evil.terminalCount = terminalCount();
                    return add_evil_points(user, otherUser, points, timer, mode, world_.evil, bridge);
                }

                bool addEvilPoints(int user, int otherUser, std::int32_t points, std::uint8_t timer, bool mode) override
                {
                    return addEvilPoints(user, otherUser, points, timer, static_cast<std::uint8_t>(mode)) != 0;
                }

                bool checkConfusion(int user, PlayerRecord &player) override
                {
                    if ((player.flagsAt6F4 & 0x0080u) == 0)
                    {
                        return false;
                    }

                    class ConfusionBridge final : public ConfusionRuntime, public DynamicPlayerStats
                    {
                        public:
                            ConfusionBridge(MonsterCombatAdapter &parent) : parent_(parent)
                            {
                            }

                            int currentUser() const override
                            {
                                return parent_.currentUser();
                            }

                            void append(std::string_view value) override
                            {
                                parent_.append(value);
                            }

                            void tell_user(int user) override
                            {
                                parent_.tell_user(user);
                            }

                            void clrprf() override
                            {
                                parent_.clrprf();
                            }

                            void tell_room(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d,
                                           std::uint8_t e, std::uint8_t f) override
                            {
                                parent_.tell_room(map, room, a, b, c, d, e, f);
                            }

                            void appendNameFormat(std::string_view format, const char *name) override
                            {
                                parent_.appendItemFormat(format, name);
                            }

                            void setEcho(int user, bool enabled) override
                            {
                                parent_.host_.peers.at(user).state->echo = enabled;
                            }

                            void update_dynamic_stats(PlayerRecord *player) override
                            {
                                wccmmud::update_dynamic_stats(player, parent_.world_.content, parent_.world_.content,
                                                              parent_.world_.content, parent_.world_.content);
                            }

                        private:
                            MonsterCombatAdapter &parent_;
                    } bridge(*this);

                    return check_confusion(
                        user, &player, bridge,
                        static_cast<UserAbilities &>(static_cast<FighterConstructionRuntime &>(*this)), world_.messages,
                        static_cast<PlayerRecords &>(static_cast<FighterConstructionRuntime &>(*this)), bridge,
                        random_);
                }

                std::uint32_t playerDeathResult(int user) const override
                {
                    const auto found = playerDeaths_.find(user);
                    return found == playerDeaths_.end() ? 0 : found->second;
                }

                std::uint32_t checkKillUser(PlayerRecord &player, int user) override
                {
                    if (player.healthAtB0 > 0)
                    {
                        return 0;
                    }
                    if (user < 0 || user >= terminalCount() || !host_.peers[user].fighting)
                    {
                        return 0;
                    }

                    struct CurrentUserScope
                    {
                            PlayerCommandHost &host;
                            int previous;

                            ~CurrentUserScope()
                            {
                                host.currentUser = previous;
                            }
                    } scope{host_, host_.currentUser};

                    host_.currentUser = user;
                    const auto outcome = resolveSharedLifecycleDeath(world_, &player, user, random_, host_, buffer_);
                    // Existing host consumers distinguish final deletion as2; the native
                    // result remains0/1 and is recorded separately by the lifecycle bridge.
                    const auto result = outcome.playerCleared ? 2u : outcome.nativeResult;
                    if (result != 0)
                    {
                        playerDeaths_[user] = std::max(playerDeathResult(user), static_cast<std::uint32_t>(result));
                    }
                    if (result != 0)
                    {
                        kill_autocombat(user, true, *host_.autocombat,
                                        static_cast<PlayerRecords &>(static_cast<FighterConstructionRuntime &>(*this)));
                    }
                    return static_cast<std::uint32_t>(result);
                }

                bool checkKillMonster(MonsterRecord &monster, int killerUser) override
                {
                    if (retiredMonsters_.count(monster.number))
                    {
                        return true;
                    }
                    if (monster.currentHealthAt18 > 0)
                    {
                        return false;
                    }

                    class DeathBridge final : public MonsterDeathRuntime, public RoomItemPlacement
                    {
                        public:
                            DeathBridge(MonsterCombatAdapter &parent) : parent_(parent)
                            {
                            }

                            int currentUser() const override
                            {
                                return parent_.currentUser();
                            }

                            void append(std::string_view value) override
                            {
                                parent_.append(value);
                            }

                            void tell_user(int user) override
                            {
                                parent_.tell_user(user);
                            }

                            void clrprf() override
                            {
                                parent_.clrprf();
                            }

                            void tell_room(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d,
                                           std::uint8_t e, std::uint8_t f) override
                            {
                                parent_.tell_room(map, room, a, b, c, d, e, f);
                            }

                            RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                            {
                                return parent_.get_room_data(room, map);
                            }

                            const MonsterRecord *get_monster_data(std::uint32_t number) override
                            {
                                return parent_.get_monster_data(number);
                            }

                            const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                            {
                                return parent_.get_known_monster_data(number);
                            }

                            const ItemRecord *get_item_data(std::uint32_t number) override
                            {
                                return parent_.get_item_data(number);
                            }

                            KnownMonsterRecord *getKnownMonsterForUpdate(std::uint32_t number) override
                            {
                                return parent_.world_.content.knownMonsterForUpdate(number);
                            }

                            ItemRecord *getItemForUpdate(std::uint32_t number) override
                            {
                                return parent_.getItemForUpdate(number);
                            }

                            void performDeathSpell(std::uint16_t spell, KnownMonsterRecord &known,
                                                   MonsterRecord &monster) override
                            {
                                castWorldMonsterDeathSpell(parent_.world_, spell, known, monster, parent_.random_,
                                                           parent_.host_, parent_.buffer_);
                            }

                            bool removeLogicalFromMonster(ItemRecord &item, std::uint32_t number) override
                            {
                                return remove_logical_from_monster(
                                    &item, number, parent_.world_,
                                    static_cast<ItemOwnerRuntime &>(static_cast<PlayerMonsterCastRuntime &>(parent_)));
                            }

                            void disposeItemInRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item,
                                                   std::int32_t uses) override
                            {
                                dispose_of_item_in_room(room, map, item, uses, parent_.disposal_, *this, *this);
                            }

                            int addItemToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden,
                                              std::int32_t uses) override
                            {
                                return add_item_to_room(
                                    room, map, item, hidden, uses, *this, *this, parent_.world_,
                                    static_cast<ItemOwnerRuntime &>(static_cast<PlayerMonsterCastRuntime &>(parent_)));
                            }

                            int deleteMonster(std::uint32_t number) override
                            {
                                if (!parent_.world_.get_monster_data(number))
                                {
                                    return 1;
                                }
                                parent_.retiredMonsters_.insert(number);
                                return 0;
                            }

                            void recycleMonsterNumber(std::uint32_t number) override
                            {
                                auto &numberState = parent_.world_.monsterGeneration.uniqueNumbers;
                                if (numberState.releasedNumbers.empty())
                                {
                                    numberState.staleTailNumber.reset();
                                }
                                numberState.releasedNumbers.push_front(number);
                            }

                            std::uint16_t currentPackedDate() override
                            {
                                return parent_.host_.today();
                            }

                            std::uint16_t currentPackedTime() override
                            {
                                return parent_.world_.packedTimeNow();
                            }

                        private:
                            MonsterCombatAdapter &parent_;
                    } bridge(*this);

                    return check_kill_monster(&monster, killerUser, world_.monsterCycleStartMinutes,
                                              world_.currencyNames(), world_.messages, bridge);
                }

                std::uint8_t useMonsterTarget(const ItemRecord &sourceItem, int user, std::uint32_t targetMonster,
                                              std::int32_t actionType) override
                {
                    return use_monster_target(&sourceItem, user, targetMonster, actionType,
                                              static_cast<UseMonsterTargetRuntime &>(*this));
                }

                void distributeExperience(int, std::uint32_t, int, std::uint32_t, std::uint32_t,
                                          std::uint32_t) override;

                void killAutocombatAgainstMonster(std::uint32_t monster) override
                {
                    class PlayerBridge final : public PlayerRecords, public GameSessions
                    {
                        public:
                            PlayerBridge(MonsterCombatAdapter &parent) : parent_(parent)
                            {
                            }

                            PlayerRecord *get_player(int user) override
                            {
                                return parent_.get_player(user);
                            }

                            int terminalCount() const override
                            {
                                return parent_.terminalCount();
                            }

                            HostUserView usroff(int user) override
                            {
                                return parent_.usroff(user);
                            }

                            std::int32_t gameModule() const override
                            {
                                return 1;
                            }

                            std::uint8_t runtimeState(int user) const override
                            {
                                return parent_.runtimeState(user);
                            }

                        private:
                            MonsterCombatAdapter &parent_;
                    } bridge(*this);

                    kill_autocombat_against_monster(static_cast<int>(monster), *host_.autocombat, bridge, bridge);
                }

                SpellRecord *allocateSpell(std::int32_t number) override
                {
                    auto *result = world_.allocateSpellCopy(static_cast<std::uint32_t>(number));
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

                void freeSpell(SpellRecord *&spell) override
                {
                    spells_.erase(spell);
                    world_.freeSpellCopy(spell);
                }

                bool userCanUseSpell(const PlayerRecord &player, const SpellRecord &spell) override
                {
                    return user_can_use_spell(
                        &player, &spell, static_cast<PlayerMonsterCastRuntime &>(*this),
                        static_cast<PlayerMonsterCastRuntime &>(*this), equipment_,
                        static_cast<BufferedGameOutput &>(static_cast<UseMonsterTargetRuntime &>(*this)));
                }

                bool castMonsterTarget(SpellRecord &spell, int user, std::uint32_t monster, bool fromItem) override
                {
                    MonsterTargetCastSettings settings{};
                    settings.combatRoomPolicy = world_.settings.combatRoomPolicy;
                    settings.arenaCombatExemption = world_.deathSettings.arenaRescueEnabled;
                    return cast_monster_target(&spell, user, monster, fromItem, *host_.autocombat, settings,
                                               world_.messages, world_, static_cast<PlayerMonsterCastRuntime &>(*this));
                }

                SpellToldFlags &spellToldFlags() override
                {
                    return told_;
                }

                char *protectedMonsterNameBuffer() override
                {
                    return protectedName_.data();
                }

                bool failureMessageAlreadyTold() const override
                {
                    return told_.at485964 != 0;
                }

                void displaySpellSuccess(int casterUser, int targetUser, const SpellRecord &spell,
                                         const PlayerRecord *caster, const char *targetName,
                                         std::int32_t value) override
                {
                    class DisplayBridge final : public PlayerSpellDisplayRuntime
                    {
                        public:
                            DisplayBridge(MonsterCombatAdapter &parent) : parent_(parent)
                            {
                            }

                            PlayerRecord *get_player(int user) override
                            {
                                return parent_.get_player(user);
                            }

                            int currentUser() const override
                            {
                                return parent_.currentUser();
                            }

                            void append(std::string_view text) override
                            {
                                parent_.append(text);
                            }

                            void tell_user(int user) override
                            {
                                parent_.tell_user(user);
                            }

                            void clrprf() override
                            {
                                parent_.clrprf();
                            }

                            void tell_room(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d,
                                           std::uint8_t e, std::uint8_t f) override
                            {
                                parent_.tell_room(map, room, a, b, c, d, e, f);
                            }

                            std::string_view spellColour(std::uint8_t, bool restorative) const override
                            {
                                return restorative ? "\x1b[1;34m" : "\x1b[1;31m";
                            }

                            void prfPrompt(int user) override
                            {
                                parent_.prfPrompt(user);
                            }

                        private:
                            MonsterCombatAdapter &parent_;
                    } display(*this);

                    display_spell_success(casterUser, targetUser, &spell, caster, targetName, value, told_,
                                          world_.content, world_.messages, display);
                }

                std::string_view abilityName(std::uint16_t ability) const override
                {
                    return originalAbilityName(ability);
                }

                std::uint32_t generateMonster(std::uint32_t, std::uint32_t, std::int32_t, std::int32_t, std::int32_t,
                                              std::int32_t, std::int32_t, std::int32_t, bool) override;

                bool itemOwnerLoggingEnabled() const override
                {
                    return world_.trackLimitedItemOwners();
                }

                void logItemOwner(std::string_view line) override
                {
                    world_.logLimitedItemOwner(line);
                }

                void appendItemFormat(std::string_view format, const char *itemName) override
                {
                    const std::string pattern(format);
                    std::array<char, 512> text{};
                    std::snprintf(text.data(), text.size(), pattern.c_str(), itemName);
                    append(text.data());
                }

                void appendPlayerItemFormat(std::string_view format, const char *playerName,
                                            const char *itemName) override
                {
                    const std::string pattern(format);
                    std::array<char, 512> text{};
                    std::snprintf(text.data(), text.size(), pattern.c_str(), playerName, itemName);
                    append(text.data());
                }

            private:
                WorldRuntime &world_;
                RandomSource &random_;
                PlayerCommandHost &host_;
                std::string localBuffer_;
                std::string &buffer_;
                SpellToldFlags told_{};
                EquipmentUseState equipment_{};
                std::array<char, 256> protectedName_{};
                std::map<SpellRecord *, bool> spells_;
                std::set<std::uint32_t> retiredMonsters_;
                std::map<int, std::uint32_t> playerDeaths_;
                ItemDisposalState disposal_{};
        };

        // The monster-versus-monster body needs a narrower interface than player
        // combat. Delegate to the same owner of death, room output and mutable active
        // records so a killed defender stays valid until the native call returns.
        class MonsterMonsterCombatBindings final : public MonsterCombatResolutionRuntime
        {
            public:
                explicit MonsterMonsterCombatBindings(MonsterCombatAdapter &common) : common_(common)
                {
                }

                int currentUser() const override
                {
                    return common_.currentUser();
                }

                void append(std::string_view text) override
                {
                    common_.append(text);
                }

                void tell_user(int user) override
                {
                    common_.tell_user(user);
                }

                void clrprf() override
                {
                    common_.clrprf();
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int first, int second, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    common_.tell_room(map, room, first, second, visibility, blind, prompt, colour);
                }

                const MonsterRecord *get_monster_data(std::uint32_t number) override
                {
                    return common_.get_monster_data(number);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                {
                    return common_.get_known_monster_data(number);
                }

                MonsterRecord *getMonsterForUpdate(std::uint32_t number) override
                {
                    return common_.getMonsterForUpdate(number);
                }

                const SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    return common_.get_spell_data(number);
                }

                const ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return common_.get_item_data(number);
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t second) override
                {
                    return common_.genrdn(first, second);
                }

                bool checkKillMonster(MonsterRecord &monster, int killerUser) override
                {
                    return common_.checkKillMonster(monster, killerUser);
                }

                void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                          std::uint32_t targetMonster, std::uint32_t room, std::uint32_t map) override
                {
                    common_.distributeExperience(sourceUser, amount, targetUser, targetMonster, room, map);
                }

                void killAutocombatAgainstMonster(std::uint32_t number) override
                {
                    common_.killAutocombatAgainstMonster(number);
                }

            private:
                MonsterCombatAdapter &common_;
        };

#include "monster_combat_bindings.hpp"

        void MonsterCombatAdapter::distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                                        std::uint32_t targetMonster, std::uint32_t roomNumber,
                                                        std::uint32_t mapNumber)
        {
            class ExperienceBridge final : public ExperienceDistributionRuntime
            {
                public:
                    ExperienceBridge(MonsterCombatAdapter &parent) : parent_(parent)
                    {
                    }

                    PlayerRecord *get_player(int user) override
                    {
                        return parent_.get_player(user);
                    }

                    int terminalCount() const override
                    {
                        return parent_.terminalCount();
                    }

                    void displayAutocombatBroken(int user, bool announce) override
                    {
                        parent_.displayAutocombatBroken(user, announce);
                    }

                    void addExperience(int user, std::uint32_t gained, bool display) override
                    {
                        class GainBridge final : public ExperienceGainRuntime
                        {
                            public:
                                GainBridge(MonsterCombatAdapter &parent) : parent_(parent)
                                {
                                }

                                std::uint32_t *incomingExperienceRegister() override
                                {
                                    // distribute_experience enters with EDI=&dword_4877E8.
                                    return incomingRegisterData_;
                                }

                                std::uint32_t *allocateExperiencePair() override
                                {
                                    return static_cast<std::uint32_t *>(std::calloc(2, sizeof(std::uint32_t)));
                                }

                                void freeExperiencePair(std::uint32_t *pair) override
                                {
                                    // Inferred: the stock caller's static EDI reaches the
                                    // same fatal galfree boundary if no allocation replaces it.
                                    if (pair == incomingRegisterData_)
                                    {
                                        native_fatal("galfree of distribute_experience's static EDI (00416ab9)");
                                    }
                                    std::free(pair);
                                }

                                PlayerRecord *get_player(int user) override
                                {
                                    return parent_.get_player(user);
                                }

                                const RaceRecord *get_race_data(std::uint32_t number) override
                                {
                                    return parent_.get_race_data(number);
                                }

                                const ClassRecord *get_class_data(std::uint32_t number) override
                                {
                                    return parent_.get_class_data(number);
                                }

                                GangRecord *getGangData(const char *name) override
                                {
                                    return parent_.world_.gangs.get_gang_data(name);
                                }

                                bool demoMode() const override
                                {
                                    return parent_.world_.sysop.demoMode != 0;
                                }

                                std::int32_t experienceLevelOffset() const override
                                {
                                    return parent_.world_.settings.extraExperienceLevels;
                                }

                                void tellExperienceNeedsRestructure(int user) override
                                {
                                    parent_.append(kExperienceClearLine);
                                    parent_.append("Your experience has not been restructured for the new system.\r");
                                    parent_.append("Please exit and re-enter The Realm. This should restructure your "
                                                   "experience points.\r");
                                    parent_.tell_user(user);
                                }

                                void tellExperienceNeedsTraining(int user) override
                                {
                                    parent_.append(kExperienceClearLine);
                                    parent_.append("You have progressed too far without training to acquire anymore "
                                                   "experience!\r");
                                    parent_.prfPrompt(user);
                                    parent_.tell_user(user);
                                }

                                void tellExperienceGain(int user, std::uint32_t amount) override
                                {
                                    parent_.append(kExperienceClearLine);
                                    parent_.append("You gain ");
                                    parent_.append(signedDwordDecimal(amount));
                                    parent_.append(" experience.\r");
                                    parent_.prfPrompt(user);
                                    parent_.tell_user(user);
                                }

                            private:
                                std::uint32_t incomingRegisterData_[2]{};
                                MonsterCombatAdapter &parent_;
                        } gain(parent_);

                        add_experience(user, gained, display, gain);
                    }

                private:
                    MonsterCombatAdapter &parent_;
            } bridge(*this);

            distribute_experience(sourceUser, amount, targetUser, targetMonster, roomNumber, mapNumber,
                                  *host_.autocombat, bridge);
        }

        std::uint32_t MonsterCombatAdapter::generateMonster(std::uint32_t room, std::uint32_t map,
                                                            std::int32_t ownerUser, std::int32_t monsterNumber,
                                                            std::int32_t argument5, std::int32_t maximumActive,
                                                            std::int32_t sourceUser, std::int32_t argument8,
                                                            bool fromSpell)
        {
            return generateWorldMonster(
                world_, random_, host_, room, map, ownerUser, static_cast<std::uint32_t>(monsterNumber),
                static_cast<std::uint32_t>(argument5), static_cast<std::uint32_t>(maximumActive), sourceUser,
                static_cast<std::uint8_t>(argument8), fromSpell);
        }

    } // namespace

    std::unique_ptr<SpellCombatServices> makeSpellCombatServices(WorldRuntime &world, RandomSource &random,
                                                                 PlayerCommandHost &host, std::string &output)
    {
        if (!host.autocombat)
        {
            throw NativeDependencyError("Spell combat requires shared autocombat state");
        }
        return std::make_unique<MonsterCombatAdapter>(world, random, host, &output);
    }

    int resolveMonsterUserCombat(WorldRuntime &world, RandomSource &random, AttackCommandState &attack,
                                 PlayerCommandHost &host, std::uint32_t monster, int target, std::string &output)
    {
        if (!host.autocombat)
        {
            throw NativeDependencyError("Native combat state is unavailable");
        }

        struct CurrentUserScope
        {
                PlayerCommandHost &host;
                int previous;

                ~CurrentUserScope()
                {
                    host.currentUser = previous;
                }
        } scope{host, host.currentUser};

        host.currentUser = target;
        MonsterCombatAdapter common(world, random, host, &output);
        MonsterUserCombatBindings bindings(common, world, random, host, output);
        // Native output remains in the caller's buffer until its next delivery.
        return attack_monster_user(monster, target, attack, *host.autocombat, world.messages, bindings);
    }

    int resolveMonsterMonsterCombat(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                    std::uint32_t attackerNumber, std::uint32_t defenderNumber, std::string &output)
    {
        if (!host.autocombat)
        {
            throw NativeDependencyError("Monster combat requires shared autocombat state");
        }
        MonsterCombatAdapter common(world, random, host, &output);
        MonsterMonsterCombatBindings bindings(common);
        // This native call has no player combatant. It sets both process-wide
        // attack selectors to type 5 before building either temporary fighter.
        AttackCommandState attack;
        // No user flush: room broadcasts and death handling consume the shared
        // buffer, and an early return must leave any pending bytes with the caller.
        return attack_monster_monster(attackerNumber, defenderNumber, attack, *host.autocombat,
                                      nativeCombatRatingPenalty, world.messages, bindings);
    }

    void resolveUserMonsterCombat(WorldRuntime &world, RandomSource &random, AttackCommandState &attack,
                                  PlayerCommandHost &host, int user, std::uint32_t monsterNumber)
    {
        if (!host.autocombat)
        {
            throw NativeDependencyError("Native combat state is unavailable");
        }

        // The global scheduler can dispatch a combatant other than the terminal
        // that initiated this host tick. Give callbacks the combatant's context.
        struct CurrentUserScope
        {
                PlayerCommandHost &host;
                int previous;

                ~CurrentUserScope()
                {
                    host.currentUser = previous;
                }
        } currentUserScope{host, host.currentUser};

        host.currentUser = user;
        MonsterCombatAdapter adapter(world, random, host);
        UserMonsterCombatResolutionSettings settings{};
        settings.combatRoomPolicy = world.settings.combatRoomPolicy;
        settings.dazeRounds = nativeCombatDazeRounds;
        try
        {
            attack_user_monster(user, monsterNumber, attack, *host.autocombat, settings, world.messages,
                                static_cast<UserMonsterCombatResolutionRuntime &>(adapter));
            adapter.finish();
        }
        catch (...)
        {
            adapter.finish();
            throw;
        }
    }

    void displaySharedAttackValues(WorldRuntime &world, int target, AttackCommandState &attack, RandomSource &random,
                                   PlayerCommandHost &host, std::string &pendingOutput)
    {
        MonsterCombatAdapter adapter(world, random, host, &pendingOutput);
        auto &runtime =
            static_cast<FighterConstructionRuntime &>(static_cast<UserMonsterCombatResolutionRuntime &>(adapter));
        auto &output = static_cast<RoomBroadcast &>(static_cast<UserMonsterCombatResolutionRuntime &>(adapter));
        display_attack_values(target, runtime, attack, runtime, output);
    }

} // namespace wccmmud::runtime
