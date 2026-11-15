#include "recovery_preload_runtime.hpp"

#include "buffer_lifecycle.hpp"
#include "combat_resolution_runtime.hpp"
#include "host_date.hpp"
#include "item_owner_methods.hpp"
#include "item_trail_methods.hpp"
#include "monster_quickreferences.hpp"
#include "monster_runtime.hpp"
#include "native_dependency.hpp"
#include "player_command_runtime.hpp"
#include "restock_runtime.hpp"
#include "support_methods.hpp"
#include "startup_update_session.hpp"
#include "world_runtime.hpp"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

namespace wccmmud::runtime
{
    namespace
    {

        std::tm localTime()
        {
            const auto now = std::time(nullptr);
            std::tm result{};
#ifdef _WIN32
            if (localtime_s(&result, &now) != 0)
#else
            if (!localtime_r(&now, &result))
#endif
                throw NativeDependencyError("Startup preload requires the host packed clock");
            return result;
        }

        class RecoveryQuickReferences final : public MonsterQuickReferenceStore
        {
            public:
                explicit RecoveryQuickReferences(WorldRuntime &world) : world_(world)
                {
                }

                KnownMonsterRecord &argumentBuffer() override
                {
                    return world_.monsterQuickReferenceArgumentBuffer;
                }

                void writeOutsideQuickReferenceTable(MonsterQuickReference *, std::uint32_t, std::uint32_t) override
                {
                    throw NativeDependencyError("Quick-reference native heap write requires a mapped provider");
                }

                void selectKnownMonsterTable() override
                {
                    world_.dfaSetBlk(RecordTable::knownMonster);
                }

                bool stepKnownMonster(KnownMonsterRecord &record, std::uint16_t operation) override
                {
                    return world_.dfaStepLock(&record, sizeof record, operation, 0);
                }

                void resetSelectedTable() override
                {
                    world_.dfaRstBlk();
                }

            private:
                WorldRuntime &world_;
        };

        // A new DLL process rebuilds these globals before either clean or recovery
        // preload. The recovery scan alone dereferences generated rooms without a
        // null check in stage three.
        void preparePreloadProcessState(WorldRuntime &world, bool recoveryRequested)
        {
            if (recoveryRequested)
            {
                for (const auto number : world.activeMonsterNumbers())
                {
                    const auto *monster = world.get_monster_data(number);
                    if (monster && !world.get_room_data(monster->generatedRoomAt120, monster->mapNumber))
                    {
                        throw NativeDependencyError("Recovery preload cannot dereference a missing generated room");
                    }
                }
            }
            world.monsterGeneration.uniqueNumbers = {};
            world.monsterGeneration.recoveryInProgress = 0;
            world.monsterGeneration.recoveryRequired = 0;
            // The DLL's exit free/head/tail globals start at zero in each process.
            // Host checkpoints persist queue nodes, but native stage two reconstructs
            // type-16 exit kicks; retaining those nodes would duplicate them.
            world.exits.head = world.exits.tail = world.exits.freeList = nullptr;
            world.exits.allocations.clear();
            world.exitDeadlines.clear();
            RecoveryQuickReferences references(world);
            load_monster_quickreferences(world.monsterQuickReferences, references);
        }

        class StartupPreloadAdapter final : public BufferPreloadRuntime,
                                            private ItemOwnerRuntime,
                                            private ExitUpdateScheduler
        {
            public:
                StartupPreloadAdapter(WorldRuntime &world, RandomSource &random, BufferPreloadState &state,
                                      StartupUpdateSession *update, PlayerCommandHost *liveHost = nullptr,
                                      std::function<void(std::int32_t)> schedulePreload = {},
                                      std::function<void(std::int32_t)> scheduleSave = {})
                    : world_(world), random_(random), state_(state), update_(update), autocombat_(1),
                      schedulePreload_(std::move(schedulePreload)), scheduleSave_(std::move(scheduleSave))
                {
                    init_autocombat(autocombat_, 1);
                    host_.peers.resize(1); // Native slot zero is reserved; no user is online.
                    host_.autocombat = &autocombat_;
                    host_.currentUser = 0;
                    host_.today = [] { return packHostDate(localTime()); };
                    host_.now = [] { return packHostTime(localTime()); };
                    host_.emit = [this](int user, std::string_view output)
                    {
                        if (user >= 0 && !output.empty())
                        {
                            throw NativeDependencyError("Startup preload attempted output to an offline user");
                        }
                    };
                    host_.logText = [this](std::string_view output) { world_.mudLog(output); };
                    host_.hostNotice = [this](std::string_view title, std::string_view message)
                    { world_.shocst(title, message); };
                    host_.prompt = [](int) -> std::string
                    { throw NativeDependencyError("Startup preload requested an offline user prompt"); };
                    activeHost_ = liveHost ? liveHost : &host_;
                }

                void beginCall()
                {
                    scheduled_ = false;
                }

                bool scheduled() const
                {
                    return scheduled_;
                }

                std::int32_t scheduledDelay() const
                {
                    return scheduledDelay_;
                }

                std::int32_t backgroundSaveDelayRequested() const
                {
                    return backgroundSaveDelayRequested_;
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

                const ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return world_.content.get_item_data(number);
                }

                void initializeRestocking(std::uint32_t shop) override
                {
                    initializeWorldRestockingShop(world_, random_, shop);
                }

                void resetCacheLoadCount() override
                {
                    world_.writes.attempts = 0;
                }

                std::int32_t cacheLoadCount() const override
                {
                    // Despite the interface name this is the native shared cache-write
                    // attempt DWORD at 00482014, compared signed by preload's budget.
                    const auto bits = world_.writes.attempts;
                    return bits <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())
                               ? static_cast<std::int32_t>(bits)
                               : static_cast<std::int32_t>(static_cast<std::int64_t>(bits) - 0x100000000LL);
                }

                void serviceHost(std::int32_t mode) override
                {
                    if (mode != 0 && mode != 11)
                    {
                        throw NativeDependencyError("Unknown startup preload host service mode");
                    }
                    // The original call is the diagnostic spinner. The standalone host
                    // has no cursor-addressed operator terminal, but its previous-value
                    // global still changes when display is disabled.
                    world_.diagnosticDisplay.previousValue = mode;
                }

                void schedulePreload(std::int32_t delay) override
                {
                    if (delay != 2 && delay != 4)
                    {
                        throw NativeDependencyError("Unknown startup preload continuation delay");
                    }
                    if (schedulePreload_)
                    {
                        schedulePreload_(delay);
                    }
                    scheduled_ = true;
                    scheduledDelay_ = delay;
                }

                std::uint32_t getLastActiveMonsterNumber() override
                {
                    return get_last_active_monster_number(world_);
                }

                std::uint32_t getLastKnownMonsterNumber() override
                {
                    return get_last_known_monster_number(world_);
                }

                std::int32_t buildActiveMonsterNumberList(std::uint32_t maximumNumber) override
                {
                    // The native list starts empty in a new DLL process. A failed native
                    // allocation may schedule a retry; discard a partial in-memory list.
                    world_.monsterGeneration.uniqueNumbers.releasedNumbers.clear();
                    return build_active_monster_number_list(world_.monsterGeneration.uniqueNumbers, maximumNumber,
                                                            world_);
                }

                void logMaximumActiveMonsters(std::uint32_t maximumNumber) override
                {
                    world_.mudLog("Max Active: " + std::to_string(maximumNumber) + "\n");
                }

                bool checkBeginUpdating(std::string_view file, bool fromDataDirectory) override
                {
                    return update_ && update_->checkBeginUpdating(file, fromDataDirectory);
                }

                void resetUpdateProgress() override
                {
                    // Native stage zero resets progress before each lookup.
                }

                bool fileExists(std::string_view path) override
                {
                    return std::filesystem::exists(std::filesystem::path(path));
                }

                bool corruptionPending() const override
                {
                    return update_ && update_->active();
                }

                bool startupPollsUpdatesSynchronously() const override
                {
                    return false;
                }

                void pollUpdateByConfiguredMode() override
                {
                    if (!update_)
                    {
                        throw NativeDependencyError("Recovery preload update polling is unbound");
                    }
                    update_->pollByConfiguredMode();
                }

                void pollAutomaticUpdate() override
                {
                    if (!update_)
                    {
                        throw NativeDependencyError("Recovery preload automatic update is unbound");
                    }
                    update_->pollAutomaticUpdate();
                }

                void saveAllBuffers() override
                {
                    world_.saveAllBuffers();
                }

                bool checkKillMonster(MonsterRecord &monster, int killerUser) override
                {
                    world_.monsterGeneration.recoveryInProgress = state_.recoveryMode ? 1 : 0;
                    auto combat = makeSpellCombatServices(world_, random_, *activeHost_, output_);
                    return combat->checkKillMonster(monster, killerUser);
                }

                std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t group,
                                              std::uint32_t monsterNumber, std::uint32_t minimumGeneration,
                                              std::uint32_t maximumGeneration, int sourceUser, std::uint8_t sourceFlag,
                                              bool bypassLimits) override
                {
                    // Stage 2 temporarily clears its recovery byte around each generator
                    // call. The shared world byte must mirror that same original global.
                    world_.monsterGeneration.recoveryInProgress = state_.recoveryMode ? 1 : 0;
                    const auto result = generateWorldMonster(world_, random_, *activeHost_, room, map, group,
                                                             monsterNumber, minimumGeneration, maximumGeneration,
                                                             sourceUser, sourceFlag, bypassLimits);
                    world_.monsterGeneration.recoveryInProgress = state_.recoveryMode ? 1 : 0;
                    return result;
                }

                void addItemToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden,
                                   std::int32_t uses) override
                {
                    (void)add_item_to_room(room, map, item, hidden, uses, world_, world_.content, world_, *this);
                }

                void addExitToList(std::uint32_t room, std::uint32_t map, std::uint32_t exit,
                                   std::int32_t countdown) override
                {
                    add_exit_to_list(room, map, exit, countdown, world_.exits, *this);
                }

                void showStatus(std::string_view title, std::string_view message) override
                {
                    world_.shocst(title, message);
                }

                void broadcastGame(std::string_view message) override
                {
                    if (!schedulePreload_)
                    {
                        return; // Startup has no admitted players.
                    }
                    for (std::size_t user = 0; user < activeHost_->peers.size(); ++user)
                    {
                        if (activeHost_->peers[user].player)
                        {
                            activeHost_->emit(static_cast<int>(user), message);
                        }
                    }
                }

                std::int32_t backgroundSaveDelay() const override
                {
                    return world_.settings.bufferSaveSeconds;
                }

                void scheduleBackgroundSave(std::int32_t delay) override
                {
                    // The clock is created after startup preload. Carry stage four's
                    // private kick across the host initialization boundary.
                    backgroundSaveDelayRequested_ = delay;
                    if (scheduleSave_)
                    {
                        scheduleSave_(delay);
                    }
                }

            private:
                bool itemOwnerLoggingEnabled() const override
                {
                    return world_.trackLimitedItemOwners();
                }

                void logItemOwner(std::string_view line) override
                {
                    world_.logLimitedItemOwner(line);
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
                    return world_.skpwrd(text);
                }

                const char *skpwht(const char *text) override
                {
                    return world_.skpwht(text);
                }

                void scheduleBackgroundExitUpdate(std::int32_t seconds) override
                {
                    world_.exitDeadlines.push_back(world_.elapsedMilliseconds +
                                                   static_cast<std::uint64_t>(std::max(0, seconds)) * 1000u);
                }

                WorldRuntime &world_;
                RandomSource &random_;
                BufferPreloadState &state_;
                StartupUpdateSession *update_;
                AutocombatState autocombat_;
                PlayerCommandHost host_;
                PlayerCommandHost *activeHost_ = nullptr;
                std::function<void(std::int32_t)> schedulePreload_;
                std::function<void(std::int32_t)> scheduleSave_;
                std::string output_;
                bool scheduled_ = false;
                std::int32_t backgroundSaveDelayRequested_ = 0;
                std::int32_t scheduledDelay_ = 0;
        };

    } // namespace

    std::int32_t runStartupPreload(WorldRuntime &world, RandomSource &random, bool recoveryRequested,
                                   BufferPreloadState &state, bool *updateApplied = nullptr)
    {
        StartupUpdateSession update(world); // Validate the entire source before mutation.
        preparePreloadProcessState(world, recoveryRequested);
        state = {};
        state.recoveryRequested = recoveryRequested;
        // Module init reloads option 35h after the image's pre-option value 100.
        state.rate = world.settings.initializationRate;
        // Recovery stage zero sets 00482134 before mutating callbacks. Seed that
        // shared host byte now because serviceHost is a no-op here; clean startup
        // leaves it clear. Stage two clears it around each generator call.
        state.recoveryMode = recoveryRequested;
        world.monsterGeneration.recoveryInProgress = recoveryRequested ? 1 : 0;
        StartupPreloadAdapter adapter(world, random, state, &update);
        // The original re-enters on host callbacks. During startup there are no
        // player sessions, so drain those callbacks synchronously but retain the
        // native state, cursor, budget and call order at each invocation.
        constexpr std::size_t maximumCalls = 10000000;
        for (std::size_t call = 0; call < maximumCalls; ++call)
        {
            state.hostCycleReady = true; // syscyc's 00479648 bit 0
            adapter.beginCall();
            preload_and_generate_buffers(state, adapter);
            world.monsterGeneration.recoveryInProgress = state.recoveryMode ? 1 : 0;
            if (state.restockingInitialized)
            {
                world.restockingInitialized = true;
            }
            if (state.stage == 4)
            {
                if (adapter.backgroundSaveDelayRequested() < 1)
                {
                    throw NativeDependencyError("Startup preload completed without its save callback");
                }
                update.drainAfterPreload();
                if (updateApplied)
                {
                    *updateApplied = update.pending();
                }
                return adapter.backgroundSaveDelayRequested();
            }
            if (!adapter.scheduled())
            {
                throw NativeDependencyError("Startup preload stopped before stage four");
            }
        }
        throw NativeDependencyError("Startup preload did not finish within its host callback budget");
    }

    std::int32_t runStartupRecoveryPreload(WorldRuntime &world, RandomSource &random)
    {
        return runStartupPreload(world, random, true, world.preloadState);
    }

    std::int32_t runStartupCleanPreload(WorldRuntime &world, RandomSource &random, bool *updateApplied)
    {
        return runStartupPreload(world, random, false, world.preloadState, updateApplied);
    }

    std::int32_t openLiveCleanPreload(WorldRuntime &world, RandomSource &random, StartupUpdateSession &update)
    {
        preparePreloadProcessState(world, false);
        auto &state = world.preloadState;
        state = {};
        state.rate = world.settings.initializationRate;
        world.monsterGeneration.recoveryInProgress = 0;
        StartupPreloadAdapter adapter(world, random, state, &update);
        state.hostCycleReady = true;
        adapter.beginCall();
        try
        {
            preload_and_generate_buffers(state, adapter);
        }
        catch (const std::exception &error)
        {
            throw NativeDependencyError(std::string("Clean preload stage zero: ") + error.what());
        }
        if (state.stage == 0 || state.stage >= 4 || !adapter.scheduled())
        {
            throw NativeDependencyError("Clean preload stage zero did not schedule a continuation");
        }
        return adapter.scheduledDelay();
    }

    void runLivePreloadCallback(WorldRuntime &world, RandomSource &random, BufferPreloadState &state,
                                PlayerCommandHost &host, StartupUpdateSession &update,
                                const std::function<void(std::int32_t)> &schedulePreload,
                                const std::function<void(std::int32_t)> &scheduleSave)
    {
        StartupPreloadAdapter adapter(world, random, state, &update, &host, schedulePreload, scheduleSave);
        preload_and_generate_buffers(state, adapter);
        world.monsterGeneration.recoveryInProgress = state.recoveryMode ? 1 : 0;
        if (state.restockingInitialized)
        {
            world.restockingInitialized = true;
        }
    }

} // namespace wccmmud::runtime
