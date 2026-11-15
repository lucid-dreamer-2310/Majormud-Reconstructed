#include "monster_runtime.hpp"
#include "restock_runtime.hpp"
#include "world_runtime.hpp"
#include "player_command_runtime.hpp"
#include "quarter4_command_runtime.hpp"
#include "room_command_runtime.hpp"
#include "native_dependency.hpp"
#include "monster_creation_methods.hpp"
#include "monster_aggression_methods.hpp"
#include "monster_methods.hpp"
#include "party_methods.hpp"
#include "monster_retirement_methods.hpp"
#include "combat_resolution_runtime.hpp"
#include "mail_runtime.hpp"
#include "misc_methods.hpp"

#include <cstdio>
#include <ctime>
#include <stdexcept>

namespace wccmmud::runtime
{
    namespace
    {
        std::tm localTime()
        {
            const auto timestamp = std::time(nullptr);
            const auto *value = std::localtime(&timestamp);
            if (!value)
            {
                throw std::runtime_error("Local clock is unavailable");
            }
            return *value;
        }

        // Host NOW/TODAY representations are documented by source33/INC/DNTAPI.H.
        // COFDAT counts calendar days from 1980-01-01 (DNTAPI.C:461).
        bool leapYear(int year)
        {
            return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
        }

        class MonsterGenerationAdapter final : public MonsterGenerationRuntime,
                                               public GameSessions,
                                               public MonsterSpellDisplayRuntime,
                                               public RandomEventDiagnostics
        {
            public:
                MonsterGenerationAdapter(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                         std::string *output = nullptr)
                    : world_(world), random_(random), host_(host), buffer_(output ? *output : localBuffer_)
                {
                }

                void galfree(std::uintptr_t token) override
                {
                    // UniqueMonsterNumberState has already removed the deque entry (or
                    // retained the singleton orphan). This named boundary receives the
                    // native NULL/non-NULL event; its opaque token is not a GAL pointer.
                    world_.releaseUniqueMonsterNumberNode(token);
                }

                void internalError(std::string_view message, int user) override
                {
                    const std::string text(message);
                    reportNativeInternalError(world_, user, text.c_str(), host_, buffer_);
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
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

                const SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    return world_.content.get_spell_data(number);
                }

                KnownMonsterRecord *knownMonsterForUpdate(std::uint32_t number) override
                {
                    return world_.content.knownMonsterForUpdate(number);
                }

                ItemRecord *itemForUpdate(std::uint32_t number) override
                {
                    return const_cast<ItemRecord *>(world_.content.get_item_data(number));
                }

                MonsterRecord *activeMonsterForUpdate(std::uint32_t number) override
                {
                    return world_.activeMonsterForUpdate(number);
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                bool diagnosticForCurrentUser() const override
                {
                    const int user = host_.currentUser;
                    return user >= 0 && user < terminalCount() && host_.peers[user].state &&
                           host_.peers[user].state->access.diagnosticAt00 != 0;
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

                void prfPrompt(int user) override
                {
                    append(host_.prompt(user));
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int excluded, int secondExcluded, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    broadcastQuarter4Room(world_, buffer_, map, room, excluded, secondExcluded, visibility, blind,
                                          prompt, colour, host_);
                    buffer_.clear();
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t second) override
                {
                    return random_.genrdn(first, second);
                }

                std::int32_t lngrnd(std::int32_t first, std::int32_t second) override
                {
                    // The supplied Win32 WG genrdn/lngrnd bodies use the same signed
                    // 32-bit endpoints, rand stream and extra-draw algorithm.
                    return random_.genrdn(first, second);
                }

                std::uint16_t now() override
                {
                    return world_.packedTimeNow();
                }

                std::uint16_t today() override
                {
                    const auto t = localTime();
                    return static_cast<std::uint16_t>(((t.tm_year - 80) << 9) | ((t.tm_mon + 1) << 5) | t.tm_mday);
                }

                std::uint32_t compactDate(std::uint16_t date) override
                {
                    const int year = 1980 + (date >> 9), month = (date >> 5) & 15, day = date & 31;
                    constexpr int daysInMonth[]{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
                    if (month < 1 || month > 12 || day < 1 ||
                        day > daysInMonth[month - 1] + (month == 2 && leapYear(year)))
                    {
                        throw NativeDependencyError("Monster respawn date contains an invalid DOS date");
                    }
                    int days = day - 1;
                    for (int y = 1980; y < year; ++y)
                    {
                        days += leapYear(y) ? 366 : 365;
                    }
                    for (int m = 1; m < month; ++m)
                    {
                        days += daysInMonth[m - 1] + (m == 2 && leapYear(year));
                    }
                    return static_cast<std::uint16_t>(days);
                }

                std::uint16_t minutesSinceCycle(std::uint16_t packedTime) override
                {
                    return packed_time_to_minutes(packedTime);
                }

                bool itemOwnerLoggingEnabled() const override
                {
                    return world_.trackLimitedItemOwners();
                }

                void logItemOwner(std::string_view line) override
                {
                    world_.logLimitedItemOwner(line);
                }

                void logMonsterGeneration(std::string_view text) override
                {
                    world_.monsterGenerationDiagnostics.emplace_back(text);
                }

                void appendMonsterArrivalFormat(std::string_view format, std::string_view first,
                                                std::string_view second) override
                {
                    const std::string f(format), a(first), b(second);
                    const auto size = std::snprintf(nullptr, 0, f.c_str(), a.c_str(), b.c_str());
                    if (size < 0)
                    {
                        throw std::runtime_error("Monster arrival format conversion failed");
                    }
                    std::vector<char> result(static_cast<std::size_t>(size) + 1);
                    std::snprintf(result.data(), result.size(), f.c_str(), a.c_str(), b.c_str());
                    append({result.data(), static_cast<std::size_t>(size)});
                }

                void generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t group, std::int32_t number,
                                     std::int32_t minimum, std::int32_t maximum, std::int32_t source, std::int32_t flag,
                                     bool bypass) override
                {
                    generateWorldMonster(world_, random_, host_, room, map, group, static_cast<std::uint32_t>(number),
                                         static_cast<std::uint32_t>(minimum), static_cast<std::uint32_t>(maximum),
                                         source, static_cast<std::uint8_t>(flag), bypass);
                }

                void displayMonsterSpellSuccess(int user, const SpellRecord &spell, const MonsterRecord &caster,
                                                std::string_view target, std::int32_t value) override
                {
                    const std::string name(target);
                    monster_display_spell_success(user, spell, caster, name.c_str(), value, *this, world_.messages,
                                                  *this);
                }

                void monsterCast(MonsterRecord &caster, const KnownMonsterRecord &known, int profile, int user,
                                 const void *target, std::uint16_t spell) override
                {
                    castSharedMonsterUserSpell(world_, &caster, &known, profile, user,
                                               const_cast<PlayerRecord *>(static_cast<const PlayerRecord *>(target)),
                                               spell, random_, host_, buffer_);
                }

                void monsterCastArea(MonsterRecord &caster, const KnownMonsterRecord &known, int profile,
                                     std::uint16_t spell, std::uint8_t level) override
                {
                    castSharedMonsterAreaSpell(world_, &caster, &known, profile, spell, level, random_, host_, buffer_);
                }

            private:
                WorldRuntime &world_;
                RandomSource &random_;
                PlayerCommandHost &host_;
                std::string localBuffer_;
                std::string &buffer_;
        };

        // Leave/death cleanup uses these services; the owned-monster timer binding
        // can reuse them. Native methods own eligibility and record mutations.
        class MonsterRetirementAdapter final : public MonsterRetirementRuntime,
                                               public MonsterLifecycleRuntime,
                                               public PlayerRecords
        {
            public:
                MonsterRetirementAdapter(WorldRuntime &world, PlayerCommandHost &host) : world_(world), host_(host)
                {
                }

                PlayerRecord *get_player(int user) override
                {
                    return user >= 0 && static_cast<std::size_t>(user) < host_.peers.size() ? host_.peers[user].player
                                                                                            : nullptr;
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                KnownMonsterRecord *knownMonsterForUpdate(std::uint32_t number) override
                {
                    return world_.content.knownMonsterForUpdate(number);
                }

                int deleteMonster(std::uint32_t number) override
                {
                    return world_.eraseActiveMonster(number);
                }

                std::uint16_t today() override
                {
                    if (!host_.today)
                    {
                        throw NativeDependencyError("Monster retirement requires the host packed date");
                    }
                    return host_.today();
                }

                std::uint16_t now() override
                {
                    if (!host_.now)
                    {
                        throw NativeDependencyError("Monster retirement requires the host packed time");
                    }
                    return host_.now();
                }

                void retireMonster(MonsterRecord &monster, bool recordKillDate) override
                {
                    RetiredMonsterQueue released;
                    retire_monster(monster, recordKillDate, released, *this);
                    // Both recovered list views represent 00480ea8/00480eac. Transfer
                    // the new head entry before any other operation can allocate an ID.
                    // Existing entries remain in place; the allocator consumes the tail.
                    auto &numberState = world_.monsterGeneration.uniqueNumbers;
                    auto &numbers = numberState.releasedNumbers;
                    if (numbers.empty() && !released.newestFirst.empty())
                    {
                        numberState.staleTailNumber.reset();
                    }
                    numbers.insert(numbers.begin(), released.newestFirst.begin(), released.newestFirst.end());
                }

            private:
                WorldRuntime &world_;
                PlayerCommandHost &host_;
        };

        class MonsterCreationAdapter final : public MonsterCreationRuntime
        {
            public:
                MonsterCreationAdapter(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host)
                    : world_(world), random_(random), host_(host)
                {
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                PlayerRecord *get_player(int user) override
                {
                    return user >= 0 && user < terminalCount() ? host_.peers[user].player : nullptr;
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

                std::int32_t genrdn(std::int32_t first, std::int32_t second) override
                {
                    return random_.genrdn(first, second);
                }

                std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t owner,
                                              std::int32_t monsterNumber, std::int32_t generatorArgument,
                                              std::int32_t maximumActive, std::int32_t sourceUser,
                                              std::int32_t argument8, bool fromSpell) override
                {
                    return generateWorldMonster(
                        world_, random_, host_, room, map, owner, static_cast<std::uint32_t>(monsterNumber),
                        static_cast<std::uint32_t>(generatorArgument), static_cast<std::uint32_t>(maximumActive),
                        sourceUser, static_cast<std::uint8_t>(argument8), fromSpell);
                }

            private:
                WorldRuntime &world_;
                RandomSource &random_;
                PlayerCommandHost &host_;
        };

        class MonsterAggressionAdapter final : public MonsterAggressionRuntime, public ActionMessageOutput
        {
            public:
                MonsterAggressionAdapter(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                         std::string *output = nullptr)
                    : world_(world), random_(random), host_(host), buffer_(output ? *output : localBuffer_)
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

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                const MonsterRecord *get_monster_data(std::uint32_t number) override
                {
                    return world_.get_monster_data(number);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                {
                    return world_.get_known_monster_data(number);
                }

                MonsterRecord *getMonsterForUpdate(std::uint32_t number) override
                {
                    return world_.activeMonsterForUpdate(number);
                }

                const SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    return world_.content.get_spell_data(number);
                }

                const ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return world_.content.get_item_data(number);
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t second) override
                {
                    return random_.genrdn(first, second);
                }

                int findUserByName(std::string_view name, bool exact) override
                {
                    const std::string query(name);
                    return get_user_number(query.c_str(), exact, *this, *this, world_, options_, *this);
                }

                bool checkMonsterConfusion(MonsterRecord &monster) override
                {
                    return check_monster_confusion(&monster, *this, *this, *this, world_.messages, *this, *this);
                }

                void moveMonster(std::uint32_t number, int direction, int targetUser, bool option) override
                {
                    (void)moveWorldMonster(world_, number, direction, targetUser, option, random_, host_, buffer_);
                    flushToCurrentUser();
                }

                void attackMonsterUser(std::uint32_t monster, int user) override
                {
                    auto *attack = user >= 0 && user < terminalCount() ? host_.peers[user].attack : nullptr;
                    if (!attack)
                    {
                        throw NativeDependencyError("Monster aggression requires the target's attack state");
                    }
                    (void)resolveMonsterUserCombat(world_, random_, *attack, host_, monster, user, buffer_);
                    if (!buffer_.empty())
                    {
                        host_.emit(user, buffer_);
                        buffer_.clear();
                    }
                }

                void attackMonsterMonster(std::uint32_t attackerNumber, std::uint32_t defenderNumber) override
                {
                    (void)resolveMonsterMonsterCombat(world_, random_, host_, attackerNumber, defenderNumber, buffer_);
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

                void appendNameFormat(std::string_view format, const char *name) override
                {
                    const std::string pattern(format);
                    const auto size = std::snprintf(nullptr, 0, pattern.c_str(), name);
                    if (size < 0)
                    {
                        throw NativeDependencyError("Monster confusion text could not be formatted");
                    }
                    std::vector<char> formatted(static_cast<std::size_t>(size) + 1);
                    std::snprintf(formatted.data(), formatted.size(), pattern.c_str(), name);
                    append({formatted.data(), static_cast<std::size_t>(size)});
                }

                void flushToCurrentUser()
                {
                    if (!buffer_.empty())
                    {
                        tell_user(currentUser());
                    }
                }

            private:
                WorldRuntime &world_;
                RandomSource &random_;
                PlayerCommandHost &host_;
                std::string localBuffer_;
                std::string &buffer_;
                MultipleOptions options_;
        };

        // Reuse the movement/confusion/output and combat services already bound above.
        // The original scheduler continues to own the cache cursor and every game rule.
        class MonsterUpdateAdapter final : public MonsterTickRuntime, public MonsterUpdateRuntime, public PlayerRecords
        {
            public:
                MonsterUpdateAdapter(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                     std::string &output)
                    : world_(world), random_(random), host_(host), output_(output),
                      common_(world, random, host, &output)
                {
                }

                PlayerRecord *get_player(int user) override
                {
                    return common_.get_player(user);
                }

                PlayerRecord *getPlayer(int user) override
                {
                    return get_player(user);
                }

                const SpellRecord *getSpellData(std::uint32_t number) override
                {
                    return world_.content.get_spell_data(number);
                }

                void slow_update_monster(MonsterRecord &monster) override
                {
                    wccmmud::slow_update_monster(&monster, world_.monsterUpdates.slowCycle, world_);
                }

                void medium_update_monster(MonsterRecord &monster) override
                {
                    wccmmud::medium_update_monster(&monster, world_.monsterUpdates.mediumMarker, *this);
                    // Finish the existing death service before another slot can be visited.
                    combat_.reset();
                }

                void fast_update_monster(MonsterRecord &monster) override
                {
                    wccmmud::fast_update_monster(&monster, *this);
                }

                void routineSpellUpkeep(MonsterRecord &monster, const SpellRecord &spell, std::int16_t value) override
                {
                    class Upkeep final : public SpellUpkeepRuntime
                    {
                        public:
                            explicit Upkeep(MonsterUpdateAdapter &parent) : p_(parent)
                            {
                            }

                            std::int32_t genrdn(std::int32_t a, std::int32_t b) override
                            {
                                return p_.randomInclusive(a, b);
                            }

                            std::int32_t pickValidRandomDirection(std::uint32_t map, std::uint32_t room) override
                            {
                                return p_.pickValidRandomDirection(map, room);
                            }

                            void moveMonster(std::uint32_t number, std::int32_t direction, int user, bool mode) override
                            {
                                (void)p_.moveMonster(number, direction, user, mode);
                            }

                            void appendSpellTerminationText(std::string_view) override
                            {
                                unavailable();
                            }

                            void prfPrompt(int) override
                            {
                                unavailable();
                            }

                            void tellUser(int) override
                            {
                                unavailable();
                            }

                            void knockPlayerDown(PlayerRecord &) override
                            {
                                unavailable();
                            }

                            void moveUser(int, std::uint32_t, std::int32_t) override
                            {
                                unavailable();
                            }

                            void displaySpellTermination(int, const SpellRecord &, std::uint32_t) override
                            {
                                unavailable();
                            }

                            void castNoTargetSpellCopy(std::uint16_t, int, std::uint8_t) override
                            {
                                unavailable();
                            }

                            void calculateSecondaryStats(int, std::uint8_t) override
                            {
                                unavailable();
                            }

                        private:
                            [[noreturn]] static void unavailable()
                            {
                                throw NativeDependencyError("Monster upkeep reached a player-only service");
                            }

                            MonsterUpdateAdapter &p_;
                    } upkeep(*this);

                    perform_routine_spell_monster_upkeep(&monster, &spell, value, upkeep);
                }

                void terminateSpellUpkeep(MonsterRecord &monster, const SpellRecord &spell, std::int16_t value) override
                {
                    perform_spell_termination_monster_upkeep(&monster, &spell, value);
                }

                bool checkKillMonster(MonsterRecord &monster, int user) override
                {
                    return combat().checkKillMonster(monster, user);
                }

                void distributeExperience(int source, std::uint32_t amount, int target, std::uint32_t number,
                                          std::uint32_t room, std::uint32_t map) override
                {
                    combat().distributeExperience(source, amount, target, number, room, map);
                }

                void killAutocombatAgainstMonster(std::uint32_t number) override
                {
                    combat().killAutocombatAgainstMonster(number);
                }

                bool monsterConfused(MonsterRecord &monster) override
                {
                    return common_.checkMonsterConfusion(monster);
                }

                int directionToMonsterCoordinate(std::uint32_t number, std::uint32_t room, std::uint32_t map) override
                {
                    return dir_monster_travelling_coord(number, room, map, world_, world_);
                }

                int directionToPlayerCoordinate(int user, std::uint32_t room, std::uint32_t map) override
                {
                    return dir_player_travelling_coord(user, room, map, *this, world_);
                }

                int pickValidRandomDirection(std::uint32_t map, std::uint32_t room) override
                {
                    return pick_valid_random_direction(map, room, world_, random_);
                }

                bool moveMonster(std::uint32_t number, int direction, int user, bool mode) override
                {
                    return moveWorldMonster(world_, number, direction, user, mode, random_, host_, output_) != 0;
                }

                int randomInclusive(int a, int b) override
                {
                    return random_.genrdn(a, b);
                }

                int exactUserNumber(std::string_view name) override
                {
                    return common_.findUserByName(name, true);
                }

                bool monsterHasAbility(std::uint32_t ability, const MonsterRecord &monster) override
                {
                    return monster_has_ability(ability, 0, monster, nullptr, world_, world_.content, world_.content);
                }

                void tellRoomMonsterRose(const MonsterRecord &monster) override
                {
                    // Original strings 0047fc8e/0047fcb8 and tell_room arguments.
                    common_.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[0;33m| \b \b \b \b]");
                    common_.appendNameFormat("Slightly dazed the %s rises from the floor.\r", monster.name);
                    common_.tell_room(monster.mapNumber, monster.roomNumber, -1, -1, 0, 1, 1, 0xff);
                }

                void retireMonster(MonsterRecord &monster, bool mode) override
                {
                    retireWorldMonster(world_, monster, mode, host_);
                }

            private:
                SpellCombatServices &combat()
                {
                    if (!combat_)
                    {
                        combat_ = makeSpellCombatServices(world_, random_, host_, output_);
                    }
                    return *combat_;
                }

                WorldRuntime &world_;
                RandomSource &random_;
                PlayerCommandHost &host_;
                std::string &output_;
                MonsterAggressionAdapter common_;
                std::unique_ptr<SpellCombatServices> combat_;
        };
    } // namespace

    std::unique_ptr<MonsterUpdateRuntime> makeWorldMonsterUpdateRuntime(WorldRuntime &world, RandomSource &random,
                                                                        PlayerCommandHost &host, std::string &output)
    {
        return std::make_unique<MonsterUpdateAdapter>(world, random, host, output);
    }

    void runWorldSlowCallback(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                              BackgroundRuntime &updates, const std::int32_t &delay, KickCallback self,
                              std::string &output)
    {
        MonsterGenerationAdapter adapter(world, random, host, &output);
        auto stock = makeWorldRestockRuntime(world, random, host);
        MailInputScope input(host, world.hostInput);
        background_slow(delay, self, world.background, world.monsterCache, world.writes, world.restocks, updates,
                        *stock, random, adapter, adapter, shared_direction_aliases(), adapter, world, world, world,
                        world.content);
    }

    void runWorldMonsterCreationCallback(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                         BackgroundRuntime &updates, const std::int32_t &delay, KickCallback self)
    {
        MonsterCreationAdapter adapter(world, random, host);
        background_monster_create(delay, self, world.background, updates, adapter);
    }

    void performWorldRandomEvent(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                 const std::vector<std::uint8_t> &shuffledUsers, std::string &output)
    {
        MonsterGenerationAdapter adapter(world, random, host, &output);
        MailInputScope input(host, world.hostInput);
        // background_slow draws the gate after direction aliases, even with no users.
        perform_random_event(random.genrdn(0, 100), shuffledUsers, adapter, world, world, world.content, adapter,
                             random, adapter, adapter, world.textBuffers);
    }

    void updateWorldMonsters(WorldRuntime &world, MonsterUpdateKind kind, bool beginPass, RandomSource &random,
                             PlayerCommandHost &host, std::string &output)
    {
        MonsterUpdateAdapter adapter(world, random, host, output);
        auto &state = world.monsterUpdates;
        auto &cache = world.monsterCache;
        switch (kind)
        {
        case MonsterUpdateKind::slow:
            if (beginPass)
            {
                slow_update_monsters(state, cache, adapter);
            }
            else
            {
                slow_update_next_monster(state, cache, adapter);
            }
            break;
        case MonsterUpdateKind::medium:
            if (beginPass)
            {
                medium_update_monsters(state, cache, adapter);
            }
            else
            {
                medium_update_next_monster(state, cache, adapter);
            }
            break;
        case MonsterUpdateKind::fast:
            if (beginPass)
            {
                fast_update_monsters(state, cache, adapter);
            }
            else
            {
                fast_update_next_monster(state, cache, adapter);
            }
            break;
        }
    }

    void retireWorldMonster(WorldRuntime &world, MonsterRecord &monster, bool recordKillDate, PlayerCommandHost &host)
    {
        MonsterRetirementAdapter adapter(world, host);
        adapter.retireMonster(monster, recordKillDate);
    }

    void dismissWorldUserAngels(WorldRuntime &world, int user, PlayerCommandHost &host)
    {
        MonsterRetirementAdapter adapter(world, host);
        dismiss_users_angels(user, adapter, world.monsterCache, world, adapter);
    }

    void createWorldMonsters(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                             MonsterCreationState &state)
    {
        MonsterCreationAdapter adapter(world, random, host);
        create_monsters(state, adapter);
    }

    std::unique_ptr<MonsterAggressionRuntime> makeWorldMonsterAggressionRuntime(WorldRuntime &world,
                                                                                RandomSource &random,
                                                                                PlayerCommandHost &host,
                                                                                std::string &output)
    {
        return std::make_unique<MonsterAggressionAdapter>(world, random, host, &output);
    }

    void updateWorldMonsterAggression(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                      const std::vector<std::uint8_t> &shuffledUsers)
    {
        if (!host.autocombat)
        {
            throw NativeDependencyError("Monster aggression requires shared combat state");
        }
        MonsterAggressionAdapter adapter(world, random, host);
        update_monster_aggression(shuffledUsers, *host.autocombat, adapter);
        adapter.flushToCurrentUser();
    }

    void selectWorldMonsterSpell(WorldRuntime &world, const KnownMonsterRecord &known, MonsterRecord &monster, int user,
                                 PlayerRecord &target, RandomSource &random, PlayerCommandHost &host,
                                 std::string &output)
    {
        MonsterGenerationAdapter adapter(world, random, host, &output);
        select_random_monster_spell(&known, &monster, user, &target, world.content, adapter);
    }

    void castWorldMonsterDeathSpell(WorldRuntime &world, std::uint16_t spell, const KnownMonsterRecord &known,
                                    MonsterRecord &monster, RandomSource &random, PlayerCommandHost &host,
                                    std::string &output)
    {
        MonsterGenerationAdapter adapter(world, random, host, &output);
        // Original check_kill_monster, 00425159..0042518e. The killer is not a
        // spell target; type 0/8 therefore retain the native null-target no-op.
        dispatch_monster_spell(spell, 1, known, monster, -1, nullptr, world.content, adapter);
    }

    std::uint32_t generateWorldMonster(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                       std::uint32_t room, std::uint32_t map, std::int32_t group, std::uint32_t number,
                                       std::uint32_t minimum, std::uint32_t maximum, int sourceUser,
                                       std::uint8_t sourceFlag, bool bypass)
    {
        MonsterGenerationAdapter adapter(world, random, host);
        MonsterGenerationSettings settings;
        settings.cycleStartMinutes = world.monsterCycleStartMinutes;
        settings.defaultRegenerationDelay = static_cast<std::uint16_t>(world.sysop.regenerationMinutes);
        settings.combatRoomPolicy = world.settings.combatRoomPolicy;
        settings.generationDiagnostics = world.sysop.extendedDiagnostics != 0;
        return generate_monster(room, map, group, number, minimum, maximum, sourceUser, sourceFlag, bypass,
                                world.monsterGeneration, world.monsterQuickReferences, settings, world, world.content,
                                world.messages, adapter);
    }
} // namespace wccmmud::runtime
