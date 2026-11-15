#include "quarter4_command_runtime.hpp"
#include "native_dependency.hpp"
#include "player_command_runtime.hpp"
#include "player_store.hpp"
#include "command_input.hpp"
#include "sysop_adapter_base.hpp"
#include "mail_methods.hpp"
#include "monster_runtime.hpp"
#include "room_command_runtime.hpp"
#include "support_methods.hpp"
#include "party_methods.hpp"
#include "misc_methods.hpp"
#include "limited_item_refresh.hpp"
#include "diagnostic_methods.hpp"
#include "logging_methods.hpp"
#include "host_date.hpp"
#include "mail_runtime.hpp"
#include "vacation_methods.hpp"
#include "experience_level_methods.hpp"
#include "game_methods.hpp"
#include "equipment_methods.hpp"
#include "related_methods.hpp"
#include "active_user_methods.hpp"
#include "main_command_parser.hpp"
#include "recovery_remote_methods.hpp"
#include "item_owner_methods.hpp"
#include "logging_methods.hpp"
#include "addon_methods.hpp"
#include "sysop_user_report_methods.hpp"
#include "long_text_methods.hpp"
#include "runtime_helpers.hpp"
#include "stored_player_table.hpp"
#include "combat_resolution_runtime.hpp"
#include <cstdlib>
#include <cstring>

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

        class WorldBufferClock final : public BufferStatisticsClock
        {
            public:
                explicit WorldBufferClock(const WorldRuntime &world) : world_(world)
                {
                }

                std::uint32_t hrtval() override
                {
                    // The standalone update clock supplies milliseconds. Preserve the
                    // imported hrtval's 32-bit 16.16-second report shape.
                    return static_cast<std::uint32_t>((world_.elapsedMilliseconds * std::uint64_t{65536}) / 1000);
                }

            private:
                const WorldRuntime &world_;
        };

        // The imported internal_error routine reports by mail and returns. Keep that
        // command-local policy separate from WorldRuntime's still-throwing generic
        // database boundary while forwarding the owner-table operations unchanged.
        class SysopOwnerDatabase final : public RecordDatabase
        {
            public:
                SysopOwnerDatabase(WorldRuntime &world, PlayerCommandHost &host, CommandInput &input,
                                   std::string &output)
                    : world_(world), host_(host), input_(input), output_(output)
                {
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

                bool dfaAcqAbsLock(void *record, std::size_t bytes, std::uint32_t position, int number,
                                   int lock) override
                {
                    return world_.dfaAcqAbsLock(record, bytes, position, number, lock);
                }

                void dfaGetAbsLock(void *record, std::uint32_t position, int number, int lock) override
                {
                    world_.dfaGetAbsLock(record, position, number, lock);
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
                    const std::string terminated(message);
                    MailInputScope mailInput(host_, input_);
                    reportNativeInternalError(world_, user, terminated.c_str(), host_, output_);
                }

                void shocst(std::string_view title, std::string_view message) override
                {
                    world_.shocst(title, message);
                }

            private:
                WorldRuntime &world_;
                PlayerCommandHost &host_;
                CommandInput &input_;
                std::string &output_;
        };

        class SysopNameConflict final : public UserNameConflictRuntime
        {
            public:
                explicit SysopNameConflict(WorldRuntime &world) : world_(world)
                {
                }

                std::int16_t sameas(const char *a, const char *b) override
                {
                    return world_.sameas(a, b);
                }

                std::int16_t sameto(const char *a, const char *b) override
                {
                    return world_.sameto(a, b);
                }

                const char *skpwrd(const char *text) override
                {
                    return world_.skpwrd(text);
                }

                const char *skpwht(const char *text) override
                {
                    return world_.skpwht(text);
                }

                std::uint32_t parseCommand(std::int32_t &command, const char *token) override
                {
                    std::string padded(token);
                    padded.resize(std::max<std::size_t>(16, padded.size() + 1), '\0');
                    return wccmmud::parse_command(command, padded.c_str());
                }

            private:
                WorldRuntime &world_;
        };

        class SysopAdapter final : public UnsupportedSysopAdapter,
                                   public GameSessions,
                                   public DebugRoomRuntime,
                                   public RestockRuntime,
                                   public ItemOwnerRuntime,
                                   public LongTextRuntime,
                                   public ItemListRuntime,
                                   public GangMemberReportStore,
                                   public GangMemberReportRuntime,
                                   public SysopUserReportStore,
                                   public SysopUserReportRuntime
        {
            public:
                SysopAdapter(WorldRuntime &world, const std::string &line, RandomSource &random,
                             PlayerCommandHost &host, std::string &pendingOutput)
                    : world_(world), localInput_(line), input_(host.mailInput ? *host.mailInput : localInput_),
                      random_(random), host_(host), playerTable_(world, host)
                {
                    buffer_.swap(pendingOutput);
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                const char *turnNumber() const override
                {
                    if (host_.mailServerNumber.empty())
                    {
                        throw NativeDependencyError("SYSOP LANCE requires a configured host server identity");
                    }
                    return host_.mailServerNumber.c_str();
                }

                int argumentCount() const override
                {
                    return input_.count();
                }

                char *argument(int index) override
                {
                    return input_.argument(index);
                }

                const char *input() const override
                {
                    return input_.input();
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

                SessionEntryAccess &access(int user) override
                {
                    return host_.peers.at(user).state->access;
                }

                SysopCommandScratch &scratch(int user) override
                {
                    return host_.peers.at(user).state->sysopScratch;
                }

                void btuxnf(int user, int first, int second, int third, const char *prompt) override
                {
                    host_.peers.at(user).state->pagination = {first, second, third, prompt};
                }

                void configurePagination(int user, int first, int second, int third, std::string_view prompt) override
                {
                    host_.peers.at(user).state->pagination = {first, second, third, std::string(prompt)};
                }

                void setTerminalTextSwitch(int user, int value) override
                {
                    host_.peers.at(user).state->terminalTextSwitch = value;
                }

                void appendFormattedLongText(std::string_view, const char *) override
                {
                    throw NativeDependencyError("SYSOP LIST TEXT unexpectedly requested a substitution");
                }

                char lastOutputByte() const override
                {
                    return buffer_.empty() ? '\0' : buffer_.back();
                }

                PlayerRecord *get_player(int user) override
                {
                    return lookupNativePlayerSlot(host_, user,
                                                  [this](std::string_view text, int recipient)
                                                  { world_.internal_error(text, recipient); });
                }

                PlayerRecord *player(int user) override
                {
                    return get_player(user);
                }

                GangRecord *gang(const char *name) override
                {
                    return world_.gangs.get_gang_data(name);
                }

                ItemRecord *item(std::uint32_t number) override
                {
                    return const_cast<ItemRecord *>(world_.content.get_item_data(number));
                }

                ItemRecord *itemFromName(const char *name, int scope, std::int32_t *ambiguous) override
                {
                    if (scope != 0)
                    {
                        throw NativeDependencyError("SYSOP item lookup requires the global catalog");
                    }
                    return const_cast<ItemRecord *>(get_item_from_name(name, nullptr, ambiguous, world_.content, world_,
                                                                       *this, options_,
                                                                       static_cast<DebugRoomRuntime &>(*this)));
                }

                SpellRecord *spellFromName(const char *name) override
                {
                    return const_cast<SpellRecord *>(get_spell_from_name(name, world_.content, world_, *this));
                }

                void addItemToInventory(int user, int number, std::int16_t uses, ItemRecord *item) override
                {
                    addSharedPlayerItem(world_, user, number, uses, item, random_, host_, buffer_);
                }

                void addSpellToSpellbook(int user, std::uint32_t spell) override
                {
                    add_spell_to_spellbook(user, spell, static_cast<DebugRoomRuntime &>(*this));
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                ShopRecord *get_shop_data(std::uint32_t shop) override
                {
                    return world_.get_shop_data(shop);
                }

                const MonsterRecord *get_monster_data(std::uint32_t number) override
                {
                    return world_.get_monster_data(number);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                {
                    return world_.get_known_monster_data(number);
                }

                std::string formatDate(std::uint16_t date) override
                {
                    return formatEuropeanHostDate(date);
                }

                std::string formatTime(std::uint16_t time) override
                {
                    return formatHostTime(time);
                }

                std::uint16_t today() override
                {
                    if (!host_.today)
                    {
                        throw NativeDependencyError("SYSOP report requires host date");
                    }
                    return host_.today();
                }

                std::uint16_t now() override
                {
                    if (!host_.now)
                    {
                        throw NativeDependencyError("SYSOP report requires host time");
                    }
                    return host_.now();
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t last) override
                {
                    return random_.genrdn(first, last);
                }

                void checkpoint(int phase) override
                {
                    updateNativeDiagnosticPhase(world_, phase, currentUser());
                }

                void clearStatistics() override
                {
                    auto caches = bufferCaches();
                    WorldBufferClock clock(world_);
                    clear_statistics(world_.bufferStatistics, caches, world_.bankbooks, world_.messages, world_.gangs,
                                     clock, static_cast<SysopCommandRuntime &>(*this));
                }

                void displayBufferStatistics() override
                {
                    auto caches = bufferCaches();
                    WorldBufferClock clock(world_);
                    display_buffer_statistics(world_.bufferStatistics, caches, world_.bankbooks, world_.messages,
                                              world_.gangs, clock, static_cast<SysopCommandRuntime &>(*this));
                }

                void saveBuffers(std::int32_t amount) override
                {
                    world_.saveAllBuffers(amount);
                }

                void reinitializeBuffers(std::int32_t rate, std::uint8_t recover) override
                {
                    if (world_.preloadState.readyToInitialize && rate >= 0 && !host_.schedulePreload)
                    {
                        throw NativeDependencyError("SYSOP INITIALIZE requires the module preload timer");
                    }

                    class ReinitializeHost final : public BufferReinitializeRuntime
                    {
                        public:
                            explicit ReinitializeHost(SysopAdapter &owner) : owner_(owner)
                            {
                            }

                            int currentUser() const override
                            {
                                return owner_.currentUser();
                            }

                            void append(std::string_view text) override
                            {
                                owner_.append(text);
                            }

                            void tell_user(int user) override
                            {
                                owner_.tell_user(user);
                            }

                            void clrprf() override
                            {
                                owner_.clrprf();
                            }

                            void showStatus(std::string_view title, std::string_view message) override
                            {
                                owner_.world_.shocst(title, message);
                            }

                            void schedulePreload(int delay) override
                            {
                                owner_.host_.schedulePreload(delay);
                            }

                        private:
                            SysopAdapter &owner_;
                    } runtime(*this);

                    reinitialize_buffers(rate, recover != 0, world_.preloadState, runtime);
                }

                void displayAllRestockingRequired(std::uint32_t shop) override
                {
                    display_all_restocking_required(shop, world_.restocks, world_, *this);
                }

                void displayRestocking(std::uint32_t shop) override
                {
                    displayAllRestockingRequired(shop);
                }

                void displayGangMembers(const char *name, int user) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Gang member report requires shared player storage");
                    }
                    display_gang_members(name, user, world_.gangs, static_cast<TextPrimitives &>(*this),
                                         static_cast<GangMemberReportStore &>(*this),
                                         static_cast<GangMemberReportRuntime &>(*this));
                }

                void displaySysopUserReport(int user, int mode, const char *filter) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Sysop user report requires shared player storage");
                    }
                    display_sysop_user_report(user, mode, filter, static_cast<SysopUserReportStore &>(*this),
                                              static_cast<SysopUserReportRuntime &>(*this));
                }

                GangMemberReportState &gangMemberReportState(int user) override
                {
                    return host_.peers.at(user).state->gangMemberReport;
                }

                SysopUserReportState &reportState(int user) override
                {
                    return host_.peers.at(user).state->sysopUserReport;
                }

                int getUserNumber(const char *name, bool activeOnly) override
                {
                    return userNumber(name, activeOnly ? 1 : 0);
                }

                void setHostSubstate(int user, std::int32_t substate) override
                {
                    host_.peers.at(user).state->host.substateAt1C = substate;
                }

                bool firstByReportKey(PlayerRecord &player, std::uint32_t &absolutePosition) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Gang member report requires shared player storage");
                    }
                    return host_.store->firstByReportKey(player, absolutePosition);
                }

                bool nextAfterAbsolute(std::uint32_t previousAbsolute, PlayerRecord &player,
                                       std::uint32_t &absolutePosition) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Gang member report requires shared player storage");
                    }
                    return host_.store->nextAfterAbsolute(previousAbsolute, player, absolutePosition);
                }

                bool sameIn(std::string_view query, std::string_view value) override
                {
                    const std::string queryText(query);
                    const std::string valueText(value);
                    if (queryText.size() > valueText.size())
                    {
                        return false;
                    }
                    for (std::size_t offset = 0; offset <= valueText.size() - queryText.size(); ++offset)
                    {
                        if (world_.sameto(queryText.c_str(), valueText.c_str() + offset) != 0)
                        {
                            return true;
                        }
                    }
                    return false;
                }

                void displayRoomStats(std::uint32_t room, std::uint32_t map, int user) override
                {
                    display_debug_room_stats(room, map, user, *this);
                }

                std::int16_t sameas(const char *a, const char *b) override
                {
                    return world_.sameas(a, b);
                }

                std::int16_t sameto(const char *a, const char *b) override
                {
                    return world_.sameto(a, b);
                }

                std::uint8_t findUserName(const char *name) override
                {
                    SysopNameConflict conflict(world_);
                    return find_user_name(name, playerTable_, world_, conflict) ? 1 : 0;
                }

                void rebuildUserIndex() override
                {
                    rebuild_active_user_order(*this,
                                              static_cast<PlayerRecords &>(static_cast<DebugRoomRuntime &>(*this)),
                                              host_.activeUsers ? *host_.activeUsers : localActiveUsers_);
                }

                const char *skpwrd(const char *text) override
                {
                    return world_.skpwrd(text);
                }

                const char *skpwht(const char *text) override
                {
                    return world_.skpwht(text);
                }

                std::int32_t decimalLong(const char *text) override
                {
                    return static_cast<std::int32_t>(std::strtol(text, nullptr, 10));
                }

                bool hasKey(const char *key) override
                {
                    if (!host_.hasKey)
                    {
                        throw NativeDependencyError("SYSOP host key service is unavailable");
                    }
                    return host_.hasKey(currentUser(), key);
                }

                void scheduleRoomRecovery(std::uint32_t room, std::uint32_t map, bool wholeArea) override
                {
                    RecoveryState state{world_.monsterGeneration.recoveryRequired};
                    schedule_room_recovery(room, map, wholeArea, static_cast<DebugRoomRuntime &>(*this), state,
                                           static_cast<SysopCommandRuntime &>(*this));
                }

                void restructureExperience(PlayerRecord *player) override
                {
                    restructure_experience(player);
                }

                void restoreInput() override
                {
                    input_.restore();
                }

                void parseInput() override
                {
                    input_.parse();
                }

                void append(std::string_view bytes) override
                {
                    buffer_.append(bytes);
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

                void tell_room(std::uint32_t map, std::uint32_t room, int excluded, int second, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    (void)broadcastQuarter4Room(world_, buffer_, map, room, excluded, second, visibility, blind, prompt,
                                                colour, host_);
                    buffer_.clear();
                }

                void tellGame(int excluded, std::uint32_t blockedFlags, std::uint8_t prompt,
                              std::uint8_t colour) override
                {
                    (void)broadcastQuarter4Game(world_, buffer_, excluded, blockedFlags, prompt, colour, host_);
                    buffer_.clear();
                }

                int userNumber(const char *name, std::uint8_t flag) override
                {
                    return get_user_number(name, flag != 0, *this,
                                           static_cast<PlayerRecords &>(static_cast<DebugRoomRuntime &>(*this)), *this,
                                           options_, static_cast<DebugRoomRuntime &>(*this));
                }

                std::uint8_t userInGame(int user) override
                {
                    return is_active_game_user(user, *this);
                }

                void logText(std::string_view value) override
                {
                    if (!host_.logText)
                    {
                        throw NativeDependencyError("SYSOP command log service is unavailable");
                    }
                    host_.logText(value);
                }

                void reloadIniSettings() override
                {
                    world_.reloadMudIni();
                }

                void closeMainLog() override
                {
                    close_mm_log(world_.nativeLog, world_.nativeLogRuntime);
                }

                void reopenMainLog() override
                {
                    open_mm_log(world_.nativeLog, world_.nativeLogRuntime);
                }

                void stopFollowing(int user, int follower) override
                {
                    flush();
                    stopSharedFollowing(world_, user, follower, random_, host_);
                }

                void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map,
                                   std::uint8_t skipEntryEffects) override
                {
                    flush();
                    setSharedPlayerRoom(world_, user, room, map, skipEntryEffects, random_, host_);
                }

                std::uint8_t insideAutocombat(int user) override
                {
                    if (!host_.autocombat)
                    {
                        throw NativeDependencyError("SYSOP GOTO requires shared autocombat state");
                    }
                    return is_inside_autocombat(user, *host_.autocombat);
                }

                std::uint8_t beingAttacked(int user) override
                {
                    if (!host_.autocombat)
                    {
                        throw NativeDependencyError("SYSOP GOTO requires shared autocombat state");
                    }
                    return is_being_attacked(user, *host_.autocombat, *this);
                }

                std::uint8_t inRetaliation(int user) override
                {
                    return is_in_retaliation(user, world_.evil.entries);
                }

                std::uint8_t addonEnabled(std::int32_t number) override
                {
                    // FUN_00416e53 reads the host turn number. The standalone host carries
                    // that identity with its mail service; direct WorldRuntime fixtures may
                    // instead seed the captured add-on identity used by room movement.
                    const auto &turnNumber =
                        host_.mailServerNumber.empty() ? world_.addonTurnNumber : host_.mailServerNumber;
                    return addon_is_available(static_cast<std::uint32_t>(number), turnNumber.c_str(),
                                              world_.addonEncoding, world_.addonCommands,
                                              static_cast<TextPrimitives &>(*this), "WCCADDON.SYS");
                }

                const char *addonName(std::int32_t number) override
                {
                    return addon_requirement_name(static_cast<std::uint32_t>(number)).data();
                }

                bool itemOwnerLoggingEnabled() const override
                {
                    return world_.trackLimitedItemOwners();
                }

                void logItemOwner(std::string_view line) override
                {
                    world_.logLimitedItemOwner(line);
                }

                void removeLogicalFromUser(ItemRecord *item, PlayerRecord *player) override
                {
                    SysopOwnerDatabase database(world_, host_, input_, buffer_);
                    (void)remove_logical_from_user(item, player ? player->bbsName : nullptr, database,
                                                   static_cast<ItemOwnerRuntime &>(*this));
                }

                void unequipItemAbilities(int user, PlayerRecord *player, ItemRecord *item) override
                {
                    unequip_apply_item_abilities(user, player, item);
                }

                void addExperience(int user, std::uint32_t amount, std::uint8_t flag) override
                {
                    class GainBridge final : public ExperienceGainRuntime
                    {
                        public:
                            explicit GainBridge(SysopAdapter &parent) : parent_(parent)
                            {
                            }

                            std::uint32_t *incomingExperienceRegister() override
                            {
                                // cmd_sysop enters add_experience with EDI=&dword_479100.
                                return incomingRegisterData_;
                            }

                            std::uint32_t *allocateExperiencePair() override
                            {
                                return static_cast<std::uint32_t *>(std::calloc(2, sizeof(std::uint32_t)));
                            }

                            void freeExperiencePair(std::uint32_t *pair) override
                            {
                                // Traced stock WGS terminated inside galfree on cmd_sysop's static
                                // EDI. Abort at that imported-service boundary without
                                // asking CRT free to release this unrelated C++ buffer.
                                if (pair == incomingRegisterData_)
                                {
                                    native_fatal("galfree of cmd_sysop's static EDI (00416ab9)");
                                }
                                std::free(pair);
                            }

                            PlayerRecord *get_player(int target) override
                            {
                                return parent_.get_player(target);
                            }

                            const RaceRecord *get_race_data(std::uint32_t number) override
                            {
                                return parent_.world_.content.get_race_data(number);
                            }

                            const ClassRecord *get_class_data(std::uint32_t number) override
                            {
                                return parent_.world_.content.get_class_data(number);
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

                            void tellExperienceNeedsRestructure(int target) override
                            {
                                parent_.append(kExperienceClearLine);
                                parent_.append("Your experience has not been restructured for the new system.\r");
                                parent_.append("Please exit and re-enter The Realm. This should restructure your "
                                               "experience points.\r");
                                parent_.tell_user(target);
                            }

                            void tellExperienceNeedsTraining(int target) override
                            {
                                parent_.append(kExperienceClearLine);
                                parent_.append(
                                    "You have progressed too far without training to acquire anymore experience!\r");
                                parent_.prfPrompt(target);
                                parent_.tell_user(target);
                            }

                            void tellExperienceGain(int target, std::uint32_t displayedAmount) override
                            {
                                parent_.append(kExperienceClearLine);
                                parent_.append("You gain ");
                                parent_.append(signedDwordDecimal(displayedAmount));
                                parent_.append(" experience.\r");
                                parent_.prfPrompt(target);
                                parent_.tell_user(target);
                            }

                        private:
                            std::uint32_t incomingRegisterData_[2]{};
                            SysopAdapter &parent_;
                    } bridge(*this);

                    add_experience(user, amount, flag != 0, bridge);
                }

                void calculateSecondaryStats(int user, int flag) override
                {
                    RecordDynamicPlayerStats dynamic(world_.content, world_.content, world_.content, world_.content);
                    calculate_secondary_stats(user, static_cast<std::uint8_t>(flag),
                                              static_cast<PlayerRecords &>(static_cast<DebugRoomRuntime &>(*this)),
                                              world_.content, world_.content, world_.content, world_.content, dynamic);
                }

                std::uint8_t legalLevel(std::int32_t score) override
                {
                    return get_legal_level(score);
                }

                void knockPlayerDown(int user, PlayerRecord *target) override
                {
                    knock_player_down(user, target,
                                      static_cast<PlayerRecords &>(static_cast<DebugRoomRuntime &>(*this)),
                                      static_cast<SysopCommandRuntime &>(*this));
                }

                void report(int user, PlayerReport kind)
                {
                    displaySharedPlayerReport(world_, user, kind, random_, host_, buffer_);
                }

                void showStatus(int user) override
                {
                    report(user, PlayerReport::status);
                }

                void displayInventory(int user) override
                {
                    report(user, PlayerReport::inventory);
                }

                void displayProfile(int user) override
                {
                    report(user, PlayerReport::profile);
                }

                void displayUserSpells(int user, std::int32_t command) override
                {
                    if (command != 0x14 && command != 0x6b)
                    {
                        throw NativeDependencyError("SYSOP spell report received an unexpected command");
                    }
                    report(user, command == 0x14 ? PlayerReport::spells : PlayerReport::powers);
                }

                void displayAbilities(int user) override
                {
                    report(user, PlayerReport::abilities);
                }

                void executeJailText(int user) override
                {
                    executeSharedSysopJailText(world_, user, random_, host_, buffer_);
                }

                void scanUsers(std::uint8_t mode) override
                {
                    if (mode != 1 && mode != 2)
                    {
                        throw NativeDependencyError("Unexpected SYSOP user scan mode");
                    }
                    report(currentUser(), mode == 1 ? PlayerReport::users : PlayerReport::evil);
                }

                void showCurrentEmulations() override
                {
                    show_current_emulations(world_.emulation, *this,
                                            static_cast<PlayerRecords &>(static_cast<DebugRoomRuntime &>(*this)),
                                            static_cast<DebugRoomRuntime &>(*this));
                }

                void startEmulation(int user) override
                {
                    requireEmulationIndex(user);
                    start_emulation(user, world_.emulation);
                }

                void stopEmulation(int user) override
                {
                    requireEmulationIndex(user);
                    stop_emulation(user, world_.emulation);
                }

                void listActiveMonsters(std::uint32_t start, std::uint32_t count) override
                {
                    display_list_of_all_active_monsters(start, count, world_, world_,
                                                        static_cast<DebugRoomRuntime &>(*this));
                }

                void listKnownMonsters() override
                {
                    display_list_of_all_known_monsters(world_, world_, static_cast<DebugRoomRuntime &>(*this));
                }

                void listItems() override
                {
                    display_list_of_all_items(world_.content, world_, static_cast<ItemListRuntime &>(*this));
                }

                void diagnosticLine(std::string_view text) override
                {
                    append_item_display_debug(text, world_.nativeLogRuntime);
                }

                void listNewLimitedItems() override
                {
                    class Output final : public LimitedItemListRuntime
                    {
                        public:
                            Output(SysopAdapter &adapter, WorldRuntime &world, CommandInput &input)
                                : adapter_(adapter), world_(world), input_(input)
                            {
                            }

                            LimitedItemOwnerNode *allocateOwnerNode(std::uint32_t) override
                            {
                                // 116 native bytes become a host-width pointer view on x64.
                                // A throwing host allocation retains the fatal OOM boundary.
                                return new LimitedItemOwnerNode{};
                            }

                            void freeOwnerNode(LimitedItemOwnerNode *node) override
                            {
                                delete node;
                            }

                            int currentUser() const override
                            {
                                return adapter_.currentUser();
                            }

                            void append(std::string_view text) override
                            {
                                adapter_.append(text);
                            }

                            void tell_user(int user) override
                            {
                                adapter_.tell_user(user);
                            }

                            void clrprf() override
                            {
                                adapter_.clrprf();
                            }

                            const ItemRecord *get_item_data(std::uint32_t number) override
                            {
                                return world_.content.get_item_data(number);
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

                            std::int32_t argumentCount() const override
                            {
                                return input_.count();
                            }

                            const char *argument(std::int32_t index) const override
                            {
                                return input_.argument(index);
                            }

                            std::int32_t atol(const char *text) const override
                            {
                                return static_cast<std::int32_t>(std::strtol(text, nullptr, 10));
                            }

                            std::string_view gangHouseName(std::uint16_t value) const override
                            {
                                static constexpr std::string_view names[] = {"None",
                                                                             "Red Gang House",
                                                                             "Orange Gang House",
                                                                             "Yellow Gang House",
                                                                             "Green Gang House",
                                                                             "Violet Gang House",
                                                                             "Blue Gang House",
                                                                             "Black Gang House",
                                                                             "Silver Gang House",
                                                                             "Gold Gang House",
                                                                             "White Gang House"};
                                if (value >= sizeof names / sizeof names[0])
                                {
                                    throw NativeDependencyError(
                                        "Original NEWLIMITED gang house index reads outside its pointer table");
                                }
                                return names[value];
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

                            bool dfaAcqLock(void *record, std::size_t bytes, const void *key, std::size_t keyBytes,
                                            int number, int operation, int lock) override
                            {
                                return world_.dfaAcqLock(record, bytes, key, keyBytes, number, operation, lock);
                            }

                            std::uint32_t dfaAbs() override
                            {
                                return world_.dfaAbs();
                            }

                            bool dfaAcqAbsLock(void *record, std::size_t bytes, std::uint32_t position, int key,
                                               int lock) override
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
                                world_.internal_error(message, user);
                            }

                            void shocst(std::string_view title, std::string_view message) override
                            {
                                world_.shocst(title, message);
                            }

                        private:
                            SysopAdapter &adapter_;
                            WorldRuntime &world_;
                            CommandInput &input_;
                    } output(*this, world_, input_);

                    display_new_list_of_limited_items(output);
                }

                void listLimitedItems() override
                {
                    display_list_of_limited_items(world_.content, world_, static_cast<DebugRoomRuntime &>(*this));
                }

                void listSpells() override
                {
                    display_list_of_all_spells(world_.content, world_, static_cast<DebugRoomRuntime &>(*this));
                }

                void displayLongText(std::int32_t number, int argument2) override
                {
                    if (argument2 != 0)
                    {
                        throw NativeDependencyError("SYSOP LIST TEXT received a non-null substitution");
                    }
                    (void)display_LONG_text(static_cast<std::uint32_t>(number), nullptr, world_.content, *this);
                }

                std::uint8_t anyUserInArena() override
                {
                    return any_active_users_in_arena(
                        *this, static_cast<PlayerRecords &>(static_cast<DebugRoomRuntime &>(*this)), world_);
                }

                void repairLegacyAbilities(PlayerRecord *target) override
                {
                    normalize_loaded_player_abilities(target, world_.content, world_.content,
                                                      static_cast<DebugRoomRuntime &>(*this));
                }

                void displayAttackValues(int user) override
                {
                    auto &peer = host_.peers.at(currentUser());
                    if (!peer.attack)
                    {
                        throw NativeDependencyError("SYSOP VALUES requires the current user's shared attack state");
                    }
                    peer.attack->attackTypeAt4877E0 = world_.sysop.attackDiagnosticAt4877E0;
                    peer.attack->attackTypeAt4877E4 = world_.sysop.attackDiagnosticAt4877E4;
                    displaySharedAttackValues(world_, user, *peer.attack, random_, host_, buffer_);
                }

                void hostNotice(const char *title, std::string_view value) override
                {
                    if (!host_.hostNotice)
                    {
                        throw NativeDependencyError("SYSOP requires the host status notice service");
                    }
                    host_.hostNotice(title, value);
                }

                int findTextVariable(const char *name) override
                {
                    for (std::size_t index = 0; index < host_.textVariables.size(); ++index)
                    {
                        if (world_.sameas(name, host_.textVariables[index].name.c_str()) != 0)
                        {
                            return static_cast<int>(index);
                        }
                    }
                    return -1;
                }

                bool textVariableHasCallback(int index) override
                {
                    return index >= 0 && static_cast<std::size_t>(index) < host_.textVariables.size() &&
                           static_cast<bool>(host_.textVariables[index].callback);
                }

                const char *callTextVariable(int index) override
                {
                    if (!textVariableHasCallback(index))
                    {
                        throw NativeDependencyError("SYSOP text-variable callback is unavailable");
                    }
                    return host_.textVariables[index].callback();
                }

                std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t group,
                                              std::uint32_t monster, std::uint32_t minimum, std::uint32_t maximum,
                                              int source, std::uint8_t flag, bool bypass) override
                {
                    flush();
                    return generateWorldMonster(world_, random_, host_, room, map, group, monster, minimum, maximum,
                                                source, flag, bypass);
                }

                void printMap(std::uint32_t room, std::uint32_t map, const char *file, std::uint8_t flag,
                              std::uint8_t width, std::uint8_t height) override
                {
                    class Output final : public MapPrintRuntime
                    {
                        public:
                            Output(SysopAdapter &adapter, WorldRuntime &world) : adapter_(adapter), world_(world)
                            {
                            }

                            int currentUser() const override
                            {
                                return adapter_.currentUser();
                            }

                            void append(std::string_view bytes) override
                            {
                                adapter_.append(bytes);
                            }

                            void tell_user(int user) override
                            {
                                adapter_.tell_user(user);
                            }

                            void clrprf() override
                            {
                                adapter_.clrprf();
                            }

                            void beginMapOutputBlock() override
                            {
                                world_.dfaSetBlk(RecordTable::room);
                            }

                            void endMapOutputBlock() override
                            {
                                world_.dfaRstBlk();
                            }

                        private:
                            SysopAdapter &adapter_;
                            WorldRuntime &world_;
                    } output(*this, world_);

                    MapTraversalState state{};
                    state.includeHiddenExits = world_.sysop.extendedDiagnostics != 0;
                    // The native SYSOP MAP call passes 0, 0x1a, 7 to printmap in that order.
                    // printmap clamps its width argument from 0x1a to eight columns.
                    printmap(room, map, file, flag != 0, static_cast<std::int8_t>(width),
                             static_cast<std::int8_t>(height), state, world_, output);
                }

                std::int32_t random(std::int32_t first, std::int32_t last) override
                {
                    return random_.genrdn(first, last);
                }

                void prfPrompt(int user) override
                {
                    append(host_.prompt(user));
                }

                void flush()
                {
                    if (!buffer_.empty())
                    {
                        tell_user(currentUser());
                    }
                }

            private:
                BufferStatisticsCaches bufferCaches()
                {
                    return {world_.roomCache,  world_.itemCache,  world_.monsterCache, world_.knownMonsterCache,
                            world_.spellCache, world_.classCache, world_.raceCache,    world_.shopCache};
                }

                void requireEmulationIndex(int user) const
                {
                    // Native numeric indices can address memory outside its 256-DWORD table.
                    // Keep that unresolved memory access explicit; do not ignore the request.
                    if (user < 0 || static_cast<std::size_t>(user) >= world_.emulation.users.size())
                    {
                        throw NativeDependencyError(
                            "Original emulation index accesses memory outside the terminal table");
                    }
                }

                WorldRuntime &world_;
                CommandInput localInput_;
                CommandInput &input_;
                RandomSource &random_;
                PlayerCommandHost &host_;
                StoredPlayerTable playerTable_;
                MultipleOptions options_;
                ActiveUserListState localActiveUsers_;
                std::string buffer_;
        };

    } // namespace

    std::uint32_t handleQuarter4Sysop(WorldRuntime &world, PlayerRecord &player, const std::string &line,
                                      RandomSource &random, PlayerCommandHost &host, std::string &pendingOutput)
    {
        // Both semantic views represent DLL byte 004790e8. Commands and gameplay
        // must observe one value, including when transport output throws.
        world.sysop.arenaNormalMode = world.deathSettings.arenaRescueEnabled;

        struct ArenaAlias
        {
                WorldRuntime &world;

                ~ArenaAlias()
                {
                    world.deathSettings.arenaRescueEnabled = world.sysop.arenaNormalMode != 0;
                }
        } arenaAlias{world};

        // The DLL stores these selectors in process globals. Alias the issuing
        // session for this command, then publish writes by SYSOP VALUES even when
        // target resolution returns before displayAttackValues is called.
        struct AttackSelectorAlias
        {
                SysopCommandState &state;
                AttackCommandState *attack;

                AttackSelectorAlias(SysopCommandState &stateValue, AttackCommandState *attackValue)
                    : state(stateValue), attack(attackValue)
                {
                    if (!attack)
                    {
                        return;
                    }
                    state.attackDiagnosticAt4877E0 = attack->attackTypeAt4877E0;
                    state.attackDiagnosticAt4877E4 = attack->attackTypeAt4877E4;
                }

                ~AttackSelectorAlias()
                {
                    if (!attack)
                    {
                        return;
                    }
                    attack->attackTypeAt4877E0 = state.attackDiagnosticAt4877E0;
                    attack->attackTypeAt4877E4 = state.attackDiagnosticAt4877E4;
                }
        } attackSelectorAlias{world.sysop, host.peers.at(host.currentUser).attack};

        SysopAdapter adapter(world, line, random, host, pendingOutput);
        try
        {
            const auto result = cmd_sysop(&player, world.sysop, world.ini, adapter);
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
