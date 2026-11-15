#pragma once

#include "direction_aliases.hpp"
#include "buffer_lifecycle.hpp"
#include "user_polling_methods.hpp"

#include "misc_methods.hpp"
#include "record_caches.hpp"
#include "restock_methods.hpp"
#include "character_methods.hpp"
#include "related_methods.hpp"
#include "item_charge_methods.hpp"
#include "monster_creation_methods.hpp"
#include "monster_aggression_methods.hpp"
#include "spell_effect_methods.hpp"

#include <cstdint>
#include <memory>
#include <string_view>
#include <type_traits>
#include <vector>

namespace wccmmud
{

    class CharacterUpdateRuntime : public GameSessions
    {
        public:
            virtual int currentUser() const = 0;
            virtual void curusr(int user) = 0;
            virtual void deduct_exempt_credits(int user) = 0;
            virtual void slow_update_character(int user) = 0;
            virtual void medium_update_character(int user) = 0;
            virtual void fast_update_character(int user) = 0;
    };

    struct CharacterUpdateState
    {
            bool mediumToggle = false; // DLL 0047fb7c
    };

    void slow_update_characters(CharacterUpdateRuntime &runtime);
    void medium_update_characters(CharacterUpdateState &state, CharacterUpdateRuntime &runtime);
    void fast_update_characters(CharacterUpdateRuntime &runtime);

    class MediumCharacterRuntime : public ItemChargeRuntime,
                                   public SpellUpkeepRuntime,
                                   public RoomRecords,
                                   public ItemRecords,
                                   public SpellRecords
    {
        public:
            virtual void roomCastOnUser(int user, std::uint16_t spell) = 0;
            virtual bool checkKillUser(PlayerRecord &player, int user) = 0;
    };

    // Children of medium_update_character, separable so a check can record them.
    class MediumTickChildren
    {
        public:
            virtual ~MediumTickChildren() = default;
            virtual const MessageRecord *messageData(std::uint32_t number) = 0;             // 00433678
            virtual void removeLogicalFromUser(ItemRecord *item, const char *userName) = 0; // 0044b30c
            virtual void routineSpellUpkeep(int user, PlayerRecord *player, const SpellRecord *spell,
                                            std::int32_t value) = 0; // 00449bf0
            virtual void spellTerminationUpkeep(int user, PlayerRecord *player, const SpellRecord *spell,
                                                std::int32_t value) = 0; // 00449f4d
    };

    void medium_update_character(int user, bool castRoomSpellThisPass, MediumCharacterRuntime &runtime,
                                 MediumTickChildren &children);
    void medium_update_character(int user, bool castRoomSpellThisPass, MessageCache &messages, RecordDatabase &database,
                                 MediumCharacterRuntime &runtime);

    class SlowCharacterRuntime : public RoomBroadcast, public PlayerRecords, public ClassRecords
    {
        public:
            virtual void decrementEvilTimers(int user) = 0;
            virtual bool checkKillUser(PlayerRecord &player, int user) = 0;
            virtual void beginMessageBank() = 0;
            virtual void endMessageBank() = 0;
            virtual std::int32_t creditChargePerTick() const = 0;
            virtual bool chargeCredits(int user, std::uint32_t amount) = 0;
            virtual bool creditExemptionKeyA() const = 0;
            virtual bool creditExemptionKeyB() const = 0;
            virtual void savePlayer(int user) = 0;
            virtual void finishCreditSession(int user) = 0;
            virtual void stopPolling(int user) = 0;
            virtual HostUserView &userView(int user) = 0;
            virtual std::int32_t gameModule() const = 0;
            virtual bool suppressDepartureBroadcast(int user) const = 0;
            virtual void tellGame(int excludedUser, int argument2, std::uint8_t argument3, std::uint8_t argument4) = 0;
            virtual void rebuildUserIndex() = 0;
            virtual void updateDynamicStats(PlayerRecord &player) = 0;
            virtual void prfPrompt(int user) = 0;
            // Verified child 0043c91d (called with user -1), separable so a check can record it.
            virtual void knockPlayerDown(PlayerRecord &player);
    };

    void slow_update_character(int user, SlowCharacterRuntime &runtime);

    class MonsterUpdateRuntime
    {
        public:
            virtual ~MonsterUpdateRuntime() = default;
            virtual void slow_update_monster(MonsterRecord &monster) = 0;
            virtual void medium_update_monster(MonsterRecord &monster) = 0;
            virtual void fast_update_monster(MonsterRecord &monster) = 0;
    };

    struct MonsterUpdateState
    {
            std::uint32_t slowCycle = 0;    // DLL 0047fb8c
            std::int32_t slowPending = 0;   // DLL 0047fb88
            std::int32_t slowIndex = 0;     // DLL 0047fb84
            std::int32_t mediumMarker = 0;  // DLL 0047fb90
            std::int32_t mediumIndex = 0;   // DLL 0047fb94
            std::int32_t mediumPending = 0; // DLL 0047fb98
            std::int32_t fastIndex = 0;     // DLL 0047fb9c
            std::int32_t fastPending = 0;   // DLL 0047fba0
    };

    // Runtime edges around the two per-monster ticks. Most of these named calls
    // are reconstructed elsewhere; the interface keeps their mutation and return
    // conventions visible without coupling this scheduler file to a host engine.
    class MonsterTickRuntime
    {
        public:
            virtual ~MonsterTickRuntime() = default;
            virtual const SpellRecord *getSpellData(std::uint32_t number) = 0;
            virtual void routineSpellUpkeep(MonsterRecord &monster, const SpellRecord &spell, std::int16_t value) = 0;
            virtual void terminateSpellUpkeep(MonsterRecord &monster, const SpellRecord &spell, std::int16_t value) = 0;
            virtual bool checkKillMonster(MonsterRecord &monster, int attacker) = 0;
            virtual void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser,
                                              std::uint32_t monsterNumber, std::uint32_t roomNumber,
                                              std::uint32_t mapNumber) = 0;
            virtual void killAutocombatAgainstMonster(std::uint32_t monsterNumber) = 0;
            virtual bool monsterConfused(MonsterRecord &monster) = 0;
            virtual int directionToMonsterCoordinate(std::uint32_t destination, std::uint32_t roomNumber,
                                                     std::uint32_t mapNumber) = 0;
            virtual int directionToPlayerCoordinate(int user, std::uint32_t roomNumber, std::uint32_t mapNumber) = 0;
            virtual int pickValidRandomDirection(std::uint32_t mapNumber, std::uint32_t roomNumber) = 0;
            // move_monster returns zero when no movement occurred.
            virtual bool moveMonster(std::uint32_t monsterNumber, int direction, int targetUser, bool option) = 0;
            virtual int randomInclusive(int minimum, int maximum) = 0;
            virtual int exactUserNumber(std::string_view name) = 0;
            virtual PlayerRecord *getPlayer(int user) = 0;
            virtual bool monsterHasAbility(std::uint32_t ability, const MonsterRecord &monster) = 0;
            virtual void tellRoomMonsterRose(const MonsterRecord &monster) = 0;
            virtual void retireMonster(MonsterRecord &monster, bool mode) = 0;
    };

    void medium_update_monster(MonsterRecord *monster, std::int32_t &monstersMovedThisPass,
                               MonsterTickRuntime &runtime);
    void fast_update_monster(MonsterRecord *monster, MonsterTickRuntime &runtime);

    void slow_update_monsters(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                              MonsterUpdateRuntime &runtime);
    void slow_update_next_monster(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                                  MonsterUpdateRuntime &runtime);
    void medium_update_monsters(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                                MonsterUpdateRuntime &runtime);
    void medium_update_next_monster(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                                    MonsterUpdateRuntime &runtime);
    void fast_update_monsters(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                              MonsterUpdateRuntime &runtime);
    void fast_update_next_monster(MonsterUpdateState &state, LogicalRecordCache<MonsterRecord> &monsters,
                                  MonsterUpdateRuntime &runtime);

    using KickCallback = void (*)();

    struct KickNode
    {
            std::uint32_t deadline = 0;
            KickCallback callback = nullptr;
            KickNode *next = nullptr;
    };

    struct KickQueue
    {
            std::uint32_t currentTick = 0; // DLL 0047fb70
            KickNode *head = nullptr;      // DLL 0047fb74
            KickNode *freeList = nullptr;  // DLL 0047fb78
            std::vector<std::unique_ptr<KickNode[]>> allocations;
    };

    // Recovered names for FUN_00421776 and FUN_004217d2.
    KickNode *allocate_kick(KickQueue &queue);
    void recycle_kick(KickNode *node, KickQueue &queue);
    void perform_kicks(KickQueue &queue);
    void my_rtkick(std::int32_t delay, KickCallback callback, KickQueue &queue);

    class BackgroundRuntime : public CharacterUpdateRuntime, public MonsterUpdateRuntime
    {
        public:
            virtual void checkpointPhase(int phase) = 0; // FUN_0040af71 boundary
            virtual void emulate_users() = 0;            // FUN_00420f9e boundary
            virtual void save_characters() = 0;
            virtual void save_next_buffer() = 0;
            virtual void rtkick(std::int32_t delay, KickCallback callback) = 0;
    };

    class EnergyBackgroundRuntime : public CharacterEnergyRuntime, public CombatRuntime, public MonsterAggressionRuntime
    {
        public:
            virtual void checkpointPhase(int phase) = 0;
    };

    void background_energy(const std::int32_t &delay, KickCallback self, KickQueue &kicks,
                           LogicalRecordCache<MonsterRecord> &monsters, AutocombatState &combat,
                           const std::vector<std::uint8_t> &shuffledUsers, PlayerRecords &players,
                           GameSessions &sessions, RandomSource &random, EnergyBackgroundRuntime &runtime);

    class InactivityRuntime : public BackgroundRuntime
    {
        public:
            virtual std::uint32_t sessionFlags(int user) const = 0;
            virtual void addSessionFlags(int user, std::uint32_t flags) = 0;
            virtual std::uint8_t inactivityMarker(int user) const = 0;
            virtual void setCurrentSubstateIfAvailable(std::int32_t substate) = 0;
            virtual void setMessageBank() = 0;
            virtual void resetMessageBank() = 0;
            virtual void byeNow(std::uint32_t reason) = 0;
            virtual void rebuildUserIndex() = 0; // FUN_0046b9f7
    };

    static_assert(std::is_same_v<std::make_unsigned_t<std::int32_t>, std::uint32_t>,
                  "Scheduler signed and unsigned DWORD views must be corresponding types");

    struct BackgroundState
    {
            BackgroundState() = default;
            BackgroundState(const BackgroundState &) = delete;
            BackgroundState &operator=(const BackgroundState &) = delete;
            BackgroundState(BackgroundState &&) = delete;
            BackgroundState &operator=(BackgroundState &&) = delete;
            SystemCycleState *systemCycle = nullptr;
            CharacterUpdateState characters;
            MonsterUpdateState monsters;
            KickQueue kicks;
            // Shared native DWORDs have multiple semantic views. These references must
            // never be copied into a different owner or synchronized only at callbacks.
            IncrementalBufferSaveState bufferSaving;
            UserPollingState polling{1, 0, 0};
            std::int32_t &saveBufferPending = bufferSaving.pendingPasses; // DLL 00482144
            std::uint32_t slowRestockCounter = 0;                         // DLL 0047fb80
            // C++ permits aliasing an integer through its corresponding unsigned type.
            // Polling reads a signed DWORD; adaptive ADD/SUB stores the same wrapping bits.
            std::uint32_t &databaseWritesPerCycle =
                reinterpret_cast<std::uint32_t &>(polling.savePeriodMultiplier); // DLL 00482d80
            std::uint32_t minimumDatabaseWritesPerCycle = 0;                     // DLL 00482d84
            std::vector<std::uint8_t> shuffledUsers;                             // DLL 004913fc
            MonsterCreationState monsterCreation;
            TextBlockBufferPool textBuffers; // DLL 00482170 reusable text records
    };

    class RandomEventDiagnostics
    {
        public:
            virtual ~RandomEventDiagnostics() = default;
            virtual void internalError(std::string_view message, int user) = 0;
    };

    void perform_random_event(std::int32_t gate, const std::vector<std::uint8_t> &shuffledUsers, PlayerRecords &players,
                              RoomRecords &rooms, MonsterRecords &monsters, TextBlockTable &blocks,
                              GameSessions &sessions, RandomSource &random, RoomBroadcast &output,
                              RandomEventDiagnostics &diagnostics, TextBlockBufferPool &buffers);
    // These callbacks read their interval globals only when rescheduling.
    // Bind delay to the shared field so nested host calls can change it.
    // The bounded execution audits include energy and monster creation.
    void background_slow(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                         LogicalRecordCache<MonsterRecord> &monsters, CacheWriteStatistics &writes,
                         RestockState &restocks, BackgroundRuntime &updates, RestockRuntime &restockRuntime,
                         RandomSource &random, RoomBroadcast &output, RandomEventDiagnostics &diagnostics,
                         DirectionAliasRuntime &aliases, PlayerRecords &players, RoomRecords &rooms, ShopRecords &shops,
                         MonsterRecords &monsterRecords, TextBlockTable &blocks);
    void background_medium(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                           LogicalRecordCache<MonsterRecord> &monsters, BackgroundRuntime &runtime);
    void background_fast(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                         LogicalRecordCache<MonsterRecord> &monsters, BackgroundRuntime &runtime);
    void background_monster_create(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                                   BackgroundRuntime &runtime, MonsterCreationRuntime &creationRuntime);
    void background_other(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                          BackgroundRuntime &runtime);
    void background_save_buffers(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                                 BackgroundRuntime &runtime);
    void background_inactivity(const std::int32_t &delay, KickCallback self, BackgroundState &state,
                               InactivityRuntime &runtime);

} // namespace wccmmud
