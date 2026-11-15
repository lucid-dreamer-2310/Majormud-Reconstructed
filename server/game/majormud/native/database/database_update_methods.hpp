#pragma once

#include "record_caches.hpp"
#include "runtime_helpers.hpp"

#include <string_view>

namespace wccmmud
{

    struct AutomaticUpdateThrottle
    {
            bool updateActive = false;  // native byte_48be18
            std::uint8_t mode = 0;      // native byte_4906c1
            std::int32_t counter = 0;   // native dword_47964c
            std::int32_t baseTicks = 0; // native dword_479640
    };

    class AutomaticUpdatePoller
    {
        public:
            virtual ~AutomaticUpdatePoller() = default;
            virtual void pollAutomaticUpdate() = 0;
    };

    // Recovered semantic name for FUN_004029d7.
    void poll_automatic_update_by_mode(AutomaticUpdateThrottle &state, std::int32_t suppliedPeriod,
                                       AutomaticUpdatePoller &poller);

    struct DatabaseUpdateProgress
    {
            bool silent = false; // native byte_48be18
            WaitCycleState waitCycle{};
    };

    // Original 0045e790/0045e8b4 host boundaries remain separate: metadata
    // buffers and the input path retain their pointer identities until consumed.
    class DatabaseUpdateOpeningRuntime : public BufferedGameOutput
    {
        public:
            virtual int accessUpdateFile(const char *path) = 0; // _access(path, 0)
            // getFileTm assigns both WORDs, including zero on a missing-file result.
            // They remain addressable by callbacks until the opener returns.
            virtual void getUpdateFileTime(const char *path, std::uint16_t *time, std::uint16_t *date) = 0;
            virtual void countUpdateFile(const char *path) = 0;               // cntdir; return ignored
            virtual std::int32_t updateFileByteCount() const = 0;             // late imported LONG
            virtual const char *formatUpdateFileSize(std::int32_t bytes) = 0; // spr %ld
            virtual const char *formatUpdateFileTime(std::uint16_t time) = 0;
            virtual const char *formatUpdateFileDate(std::uint16_t date) = 0;
            // One original PRF call: File: %s  Date: %s  Time: %s  Size: %s\r
            virtual void printUpdateFileInfo(const char *path, const char *date, const char *time,
                                             const char *size) = 0;
            // Original unbounded sprintf("%8.8s %8.8s (%s)") into a 68-byte local.
            // Retain native width/precision and overflow behavior; do not truncate.
            virtual void formatUpdateFoundNotice(char *destination, const char *date, const char *time,
                                                 const char *size) = 0;
            virtual void showUpdateStatus(const char *title, const char *message) = 0;
            // dfaOpen already pushes/selects the returned DFA. The roots still issue
            // their explicit select and only one reset; never hide the extra level.
            virtual void *openUpdateDatabase(const char *path, std::uint16_t capacity, void *owner) = 0;
            virtual void selectUpdateDatabase(void *handle) = 0;
            // dfaAcqLock(NULL, NULL, 0, 13, 0), with only AX used for truth.
            virtual bool acquireLastUpdateRecord() = 0;
            virtual void resetSelection() = 0;
            virtual void closeUpdateDatabase(void *handle) = 0;
            // begin_polling(user, original update_polling_routine0045e4e4).
            virtual void beginUpdatePolling(int user) = 0;
    };

    // Shared native globals for opening and polling. Keep the actual DFA handle;
    // a Boolean open flag cannot represent callback reloads or ownership quirks.
    struct DatabaseUpdatePollingState
    {
            void *databaseAt48BE10 = nullptr;
            std::uint32_t currentKey = 0;
            std::uint8_t automatic = 0;
            std::uint16_t saveModeAt4790EA = 0;
            std::uint8_t modeAt4906C1 = 0;
            void *knownMonsterCacheAt48205C = nullptr;
            std::int32_t maximumKnownMonsterBufferAt482C64 = 0;
    };

    class DatabaseUpdatePollingRuntime : public BufferedGameOutput
    {
        public:
            virtual void selectUpdateDatabase(void *handle) = 0;
            // dfaAcqLock(NULL, key, 0, 8, 0). The key is shared mutable storage;
            // acquisition truth and the current block buffer are independent.
            virtual bool acquireNextUpdateRecord(std::uint32_t *key) = 0;
            virtual const void *currentUpdateRecordBuffer(void *handle) = 0;
            virtual void closeUpdateDatabase(void *handle) = 0;
            virtual void resetSelection() = 0;
            virtual void applyUpdateRecord(const void *record) = 0;
            virtual void diagnosticPhase(int phase) = 0;
            virtual void stopPolling(int user) = 0;
            virtual void setCurrentUserSubstate(std::int32_t substate) = 0;
            virtual void loadMonsterQuickReferences() = 0;
            virtual void scheduleMonsterQuickReferenceReload(std::int32_t delay) = 0;
            virtual void beginLimitedItemRefresh(char mode) = 0;
            virtual void databaseUpdateProbe() = 0;
            virtual void showStatus(std::string_view title, std::string_view message) = 0;
            // Keep the caller's complete DWORD push. The callee's slot interpretation
            // belongs to the known-monster cache adapter, not this loop's counter.
            virtual void saveKnownMonsterBuffer(std::uint32_t rawSlot) = 0;
    };

    // Native callers test AL; the high EAX residue from final VOID services is
    // unspecified by their interfaces and is retained separately in raw evidence.
    bool begin_updating(const char *path, DatabaseUpdatePollingState &state, DatabaseUpdateOpeningRuntime &runtime);
    bool check_begin_updating(const char *path, DatabaseUpdatePollingState &state,
                              DatabaseUpdateOpeningRuntime &runtime);
    void update_polling_routine(DatabaseUpdatePollingState &state, DatabaseUpdatePollingRuntime &runtime);
    void automatic_update_polling_routine(DatabaseUpdatePollingState &state, DatabaseUpdatePollingRuntime &runtime);

    void update_action_record_for_import(const ActionRecord *incoming, const ActionRecord *existing,
                                         RecordDatabase &database, DatabaseUpdateProgress &progress,
                                         BufferedGameOutput &output);
    void update_text_block_for_import(const TextBlockRecord *incoming, const TextBlockRecord *existing,
                                      RecordDatabase &database, DatabaseUpdateProgress &progress,
                                      BufferedGameOutput &output);
    void update_race_record_for_import(const RaceRecord *incoming, RaceRecord *existing,
                                       DatabaseUpdateProgress &progress, BufferedGameOutput &output);
    void update_class_record_for_import(const ClassRecord *incoming, ClassRecord *existing,
                                        DatabaseUpdateProgress &progress, BufferedGameOutput &output);
    void update_room_record_for_import(const RoomRecord *incoming, RoomRecord *existing, ItemRecords &items,
                                       DatabaseUpdateProgress &progress, BufferedGameOutput &output);
    void update_item_record_for_import(const ItemRecord *incoming, ItemRecord *existing,
                                       DatabaseUpdateProgress &progress, BufferedGameOutput &output);
    void update_known_monster_for_import(const KnownMonsterRecord *incoming, KnownMonsterRecord *existing,
                                         DatabaseUpdateProgress &progress, BufferedGameOutput &output);
    void update_spell_record_for_import(const SpellRecord *incoming, SpellRecord *existing,
                                        DatabaseUpdateProgress &progress, BufferedGameOutput &output);
    void update_message_record_for_import(const MessageRecord *incoming, MessageRecord *existing,
                                          DatabaseUpdateProgress &progress, BufferedGameOutput &output);

    void insert_race_for_import(const RaceRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                BufferedGameOutput &output);
    void insert_class_for_import(const ClassRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                 BufferedGameOutput &output);
    void insert_room_for_import(const RoomRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                BufferedGameOutput &output);
    void insert_shop_for_import(const ShopRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                BufferedGameOutput &output);
    void insert_item_for_import(const ItemRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                BufferedGameOutput &output);
    void insert_spell_for_import(const SpellRecord *record, RecordDatabase &database, DatabaseUpdateProgress &progress,
                                 BufferedGameOutput &output);
    void insert_known_monster_for_import(const KnownMonsterRecord *record, RecordDatabase &database,
                                         DatabaseUpdateProgress &progress, BufferedGameOutput &output);
    void insert_message_for_import(const MessageRecord *record, RecordDatabase &database,
                                   DatabaseUpdateProgress &progress, BufferedGameOutput &output);
    void insert_text_block_for_import(const TextBlockRecord *record, RecordDatabase &database,
                                      DatabaseUpdateProgress &progress, BufferedGameOutput &output);
    void insert_action_for_import(const ActionRecord *record, RecordDatabase &database,
                                  DatabaseUpdateProgress &progress, BufferedGameOutput &output);

} // namespace wccmmud
