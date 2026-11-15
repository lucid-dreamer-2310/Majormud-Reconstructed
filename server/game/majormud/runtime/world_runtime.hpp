#pragma once
#include "auxiliary_caches.hpp"
#include "dat_store.hpp"
#include "exit_updates.hpp"
#include "native_content_runtime.hpp"
#include "quit_command_methods.hpp"
#include "runtime_settings.hpp"
#include "native_log_runtime.hpp"
#include "room_item_display_methods.hpp"
#include "support_methods.hpp"
#include "addon_methods.hpp"
#include "monster_generation_methods.hpp"
#include "forget_methods.hpp"
#include "gang_index.hpp"
#include "sysop_command_methods.hpp"
#include "session_callbacks.hpp"
#include "spell_effect_methods.hpp"
#include "no_target_cast_methods.hpp"
#include "item_trail_methods.hpp"
#include "restock_methods.hpp"
#include "scheduler_methods.hpp"
#include "user_polling_methods.hpp"
#include "command_input.hpp"
#include "profanity_runtime.hpp"
#include "room_table.hpp"
#include "autoincrement_table.hpp"
#include "buffer_lifecycle.hpp"
#include "cache_diagnostics.hpp"
#include "runtime_helpers.hpp"
#include <filesystem>
#include <functional>
#include <map>

namespace wccmmud
{
    class PlayerBufferDiagnostics;
}

namespace wccmmud::runtime
{
    struct FinalRoomEffects
    {
            bool removeRecoveryMarker = false;
            bool closeMudLog = false;
    };
    struct PlayerCommandHost;

    // Local WorldAdapter slot0 represents the supplied player. Character ticks
    // supply actual shared death services, recipients and print buffer.
    struct WorldDeathCallbacks
    {
            // Return0/1 for the native result, or host2 when the actual player was cleared.
            std::function<std::uint32_t(PlayerRecord &)> checkKillUser;
            std::string *outputBuffer = nullptr;
            UserLeaveRuntime *userLeave = nullptr;
            int nativeUser = 0; // WorldAdapter's local victim slot0 maps to this host slot.
            std::function<void(std::string_view)> tellUser;
            std::function<void(std::int32_t)> setHostSubstate;
            std::function<std::string()> prompt;
            std::function<void(std::uint32_t, std::uint32_t, int, int, int, std::uint8_t, std::uint8_t, std::uint8_t,
                               std::string_view)>
                tellRoom;
    };

    struct WorldCommandCallbacks
    {
            // Borrow the caller's live diagnostic byte, including changes during callbacks.
            std::function<std::uint8_t()> diagnosticMode;
            std::function<bool(std::string &, std::string &, std::uint32_t)> specialCommand;
            // Flush prior world output before a callback emits through the shared host.
            std::function<void(std::string &)> trainLevel;
            // Inventory lookup reports its signed missing-ID diagnostic, then clears the
            // stale slot and keeps scanning. The callback receives the adapter buffer and
            // restored command input used by the shared diagnostic host.
            std::function<void(std::string &, std::uint32_t, std::string_view)> reportMissingInventoryItem;
            std::function<std::uint32_t(std::string &)> look;
            // WorldAdapter's local user zero maps to the caller's real terminal.
            // add_delay must disable that terminal's echo before changing the byte.
            std::function<void(bool)> setEcho;
            // WorldAdapter has local player slot zero; the caller binds its real terminal.
            std::function<void(std::string &, std::uint16_t)> roomSpell;
            std::function<std::uint8_t(std::string &, const SpellRecord *, std::uint8_t)> noTargetCast;
            int castArgumentOffset = 1; // Bare spellbook fallback supplies zero, as in execute_input.
    };

    // Mutable logical records are separate from the immutable SQLite content.
    class WorldRuntime : public RoomRecords,
                         public ShopRecords,
                         public MonsterRecords,
                         public RecordDatabase,
                         public TextPrimitives
    {
        public:
            enum class RestoreMode
            {
                strict,
                // Only for a world kept out of service until native preload recovery has
                // repaired room/monster links. Ordinary startup must use strict.
                pendingRecoveryScan
            };
            explicit WorldRuntime(const DatStore &data);
            CurrencyNames currencyNames() const;
            RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override;
            ShopRecord *get_shop_data(std::uint32_t number) override;
            const MonsterRecord *get_monster_data(std::uint32_t number) override;
            const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override;
            MonsterRecord *activeMonsterForUpdate(std::uint32_t number);
            std::vector<std::uint32_t> activeMonsterNumbers() const;
            int eraseActiveMonster(std::uint32_t number);
            bool command(PlayerRecord &player, int code, const std::string &line, RandomSource &random, bool &fighting,
                         AttackCommandState &attack, std::string &output, std::uint32_t *nativeResult = nullptr,
                         const WorldCommandCallbacks *callbacks = nullptr);
            // Local test setup uses the recovered item/owner/weight operation unchanged.
            bool grantTestItem(PlayerRecord &player, std::uint32_t item, RandomSource &random, bool &fighting,
                               std::string &output);
            bool visible(PlayerRecord &player, RandomSource &random, std::string &output,
                         std::string *lightDescription = nullptr);
            void mudLog(std::string_view line);

            bool trackLimitedItemOwners() const
            {
                return ini.trackLimited != 0;
            }

            void logLimitedItemOwner(std::string_view line)
            {
                mudLog(line);
            }

            void tick(std::uint32_t milliseconds, RandomSource &random);
            int tickCharacter(PlayerRecord &player, RandomSource &random, bool &fighting, bool medium, bool slow,
                              bool castRoomSpellThisPass, PlayerCommandHost &host, std::string &pendingOutput);
            EvilEntry *allocateEvilEntry();
            void releaseEvilEntry(EvilEntry *entry);
            void decrementEvilTimers(int user);
            std::uint32_t mediumMilliseconds = 3000;
            std::uint32_t slowMilliseconds = 30000;
            std::uint32_t energyMilliseconds = 5000;
            std::uint64_t elapsedMilliseconds = 0;
            std::vector<std::uint64_t> exitDeadlines;
            void leave(PlayerRecord &player);
            void reloadMudIni(const char *iniPath = "wccmmud.ini");
            // Bind preconstructed standalone caches to the original 0043178f allocation
            // and clear sequence before restoring a saved world.
            void initializeNativeBuffers(const int &terminalCount, PlayerRecords &players,
                                         PlayerBufferDiagnostics &diagnostics);
            void saveAllBuffers(std::int32_t maximumWrites = 0);
            void saveNextBuffer();
            FinalRoomEffects prepareFinalRoom(bool retainRecoveryMarker, const std::filesystem::path &markerPath);
            // Read-only record check for bounded update fixtures. The native dispatcher
            // still uses the message cache lookup when choosing insert or update.
            bool hasMessageRecord(std::uint32_t number) const;
            std::vector<unsigned char> snapshot(bool flushBuffers = true);
            void restore(const std::vector<unsigned char> &bytes, RestoreMode mode = RestoreMode::strict);
            std::string bankRates(PlayerRecord &player, RandomSource &random);
            KillUserSettings deathSettings;
            std::function<void(std::uint32_t, std::uint32_t, std::string_view, bool)> broadcast;
            // Callback context is supplied by the host for the current player operation.
            std::function<std::string(PlayerRecord &)> prompt;
            std::function<void(PlayerRecord &)> updateRanking;
            // WG shocst is an operator notice, not a fatal error. Headless fixtures keep
            // notices here; the game host supplies its operator-log callback.
            std::function<void(std::string_view, std::string_view)> hostNotice;
            // The game host supplies the original returning diagnostic-mail boundary.
            // Detached WorldRuntime fixtures may leave it unset and retain the explicit
            // dependency failure instead of silently discarding an internal error.
            std::function<void(std::string_view, int)> reportInternalError;
            std::vector<std::string> operatorNotices;
            RuntimeSettings settings;
            ProfanityFilter profanity;
            NativeContent content;
            // DLL 00490998: one spell-copy pool shared across CAST, USE and combat
            // callbacks for the lifetime of the loaded game module.
            SpellCopyPool spellCopyPool;

            SpellRecord *allocateSpellCopy(std::uint32_t number)
            {
                return alloc_get_spell_data(number, content, spellCopyPool);
            }

            void freeSpellCopy(SpellRecord *&spell)
            {
                free_spell_data(spell, spellCopyPool);
            }

            std::vector<ActionRecord> actionRecords;
            ForgetLists forgottenUsers{0}; // Native per-terminal lists; cleared on disconnect.
            SysopCommandState sysop;
            DiagnosticDisplayState diagnosticDisplay;
            EmulationState emulation;
            BackgroundState background;             // One owner for native scheduler/poll/save globals.
            BufferStatisticsState bufferStatistics; // DLL 00482018, shared across SYSOP calls.
            BufferPreloadState preloadState;        // DLL scan globals survive startup and SYSOP callbacks.
            TextBlockBufferPool &textBuffers = background.textBuffers;
            CommandInput hostInput; // Shared WG input bytes survive parser calls and AutoPlay passes.
            FixedBufferPool256 sessionTextBuffers;

            // Original 0048BE40 is 29 status bytes; item polling also clears the
            // adjacent 0048BE5D byte with a 30-byte memset. Keep that byte contiguous.
            struct XrefStatusStorage
            {
                    std::array<char, 29> status{};
                    char adjacentAt5D = 0;
            } userItemXrefStatus;

            static_assert(sizeof(XrefStatusStorage) == 30);
            std::uint8_t xrefDeletionPending = 0;      // Original 0048BE64.
            std::uint8_t xrefDeleteConfirmed = 0;      // Original 00499BD0.
            std::uint8_t xrefItemRemovalConfirmed = 0; // Original 00499BD1.
            std::uint8_t xrefSuppressWaitCycle = 0;    // Original 0048BE18.
            WaitCycleState xrefWaitCycle;              // Original shared wait-cycle phase at 00482DE8.

            // Original init allocates 0x2a0 + 0x780 bytes for shared simple-mail work.
            // These are process-lifetime scratch buffers, not player checkpoint records.
            struct MailWorkState
            {
                    std::vector<std::uint8_t> message = std::vector<std::uint8_t>(0xa20);
                    std::string error;
            } mail;

            IniSettings ini;
            NativeLogState nativeLog;
            NativeFileLogRuntime nativeLogRuntime;
            // Process-wide native cursors and polling counter, never per-player state.
            MonsterUpdateState &monsterUpdates = background.monsters;
            UserPollingState &polling = background.polling;
            MonsterGenerationState monsterGeneration;
            // Owned-container implementation of the native GAL release boundary.
            // The integer identifies a detached entry; it is never a raw heap pointer.
            virtual void releaseUniqueMonsterNumberNode(std::uintptr_t opaqueNodeToken);
            MonsterQuickReferenceState monsterQuickReferences;
            // Persist the supplied loader buffer across startup/recovery/update callers.
            // The physical WG-wide arglist allocation remains a provider integration gap.
            KnownMonsterRecord monsterQuickReferenceArgumentBuffer{};
            std::vector<std::string> monsterGenerationDiagnostics;
            // init__wccmmud captures 0047963A once. Generation and death stamps use it
            // with the same WG packed local clock; this state is not checkpointed.
            std::uint16_t monsterCycleStartMinutes = 0;
            std::function<std::uint16_t()> packedTimeClock;

            std::uint16_t packedTimeNow() const
            {
                return packedTimeClock();
            }

            // DLL globals 004905b0/b4/b8 survive callbacks and nested room casts.
            struct RoomSpellState
            {
                    std::uint32_t destinationRoom = 0, destinationMap = 0;
                    bool applied = false;
                    SpellToldFlags told;
                    ItemDisposalState disposal;
            } roomSpells;

            NoTargetCastState noTargetSpells; // DLL globals 0048595c/60, shared by no-target and player-target casts.
            std::array<char, 256> protectedSpellMonsterName{}; // Shared 00496983 name storage.
            CacheWriteStatistics writes;
            DatabaseMessageTable messageTable;
            MessageCache messages;
            RestockState restocks; // Native process state, rebuilt from shops at startup.
            bool restockingInitialized = false;
            std::uint32_t &slowRestockCounter = background.slowRestockCounter;
            RoomItemDisplayScratch roomDisplayScratch;
            EvilPointState evil;
            std::vector<std::unique_ptr<EvilEntry>> evilNodes;
            RegistrationEncodingState addonEncoding;
            AddonCommandMap addonCommands;
            MudAddonRegistry addonRegistry;
            std::string addonTurnNumber;
            ExitUpdateQueue exits;
            BankbookCache bankbooks;
            GangCache gangs;
            // The native scheduler walks these slots, not the database's active IDs.
            // Raw pointers have the original cache lifetime and may be evicted by lookup.
            LogicalRecordCache<MonsterRecord> monsterCache;
            LogicalRecordCache<RoomRecord> roomCache;
            LogicalRecordCache<ItemRecord> itemCache;
            LogicalRecordCache<SpellRecord> spellCache;
            LogicalRecordCache<RaceRecord> raceCache;
            LogicalRecordCache<ClassRecord> classCache;
            LogicalRecordCache<KnownMonsterRecord> knownMonsterCache;
            LogicalRecordCache<ShopRecord> shopCache;
            const DatStore &data;

            std::int16_t sameto(const char *, const char *) override;
            std::int16_t sameas(const char *, const char *) override;
            const char *skpwrd(const char *) override;
            const char *skpwht(const char *) override;
            void dfaSetBlk(RecordTable) override;
            void dfaRstBlk() override;
            bool dfaQuery(const void *, std::size_t, int, int) override;
            bool dfaQueryNextPosition(int) override;
            bool dfaStepLock(void *, std::size_t, int, int) override;
            bool dfaAcqLock(void *, std::size_t, const void *, std::size_t, int, int, int) override;
            std::uint32_t dfaAbs() override;
            bool dfaAcqAbsLock(void *, std::size_t, std::uint32_t, int, int) override;
            void dfaGetAbsLock(void *, std::uint32_t, int, int) override;
            bool dfaUpdateDup(const void *, std::size_t) override;
            bool dfaInsertDup(const void *, std::size_t) override;
            bool dfaInsertVariable(const void *, std::size_t) override;
            void dfaDelete() override;
            void internal_error(std::string_view, int) override;
            void shocst(std::string_view, std::string_view) override;

        private:
            void loadSourceMessageRecords();
            RoomTable rooms_;
            void loadSourceContentRecords();
            AutoincrementTable *selectedContentTable();
            std::map<RecordTable, AutoincrementTable> contentTables_;
            // Logical active-monster database. Dirty cached copies reach this table
            // through save_monster_from_buffer; direct database reads do not flush it.
            std::map<std::uint32_t, MonsterRecord> monsters_;
            using Bytes = std::vector<unsigned char>;
            std::map<RecordTable, std::vector<Bytes>> records_;
            GangIndex gangIndex_;
            bool acquireGangRecord(void *, std::size_t, const void *, std::size_t, int, int);
            void positionGangRecord(std::size_t, int);

            struct Cursor
            {
                    RecordTable table;
                    std::size_t position;
                    int keyNumber = 0; // WG dfablk::lastkn belongs to this file.
                    bool gangPhysicalValid = false;
                    bool gangWritable = false;
                    bool gangLogicalValid = false;
                    int gangLogicalKeyNumber = 0;
                    std::vector<unsigned char> gangKeyBuffer;
                    std::uint64_t gangLogicalSequence = 0;
            } cursor_{RecordTable::bankbook, 0};

            // WG dfablk owns its position block. Selection stacks block identities;
            // nested access to the same table shares its latest position.
            std::map<RecordTable, Cursor> cursors_;
            std::vector<RecordTable> stack_;
    };
} // namespace wccmmud::runtime
