#pragma once

#include "database_update_dispatch.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace wccmmud::runtime
{
    class WorldRuntime;

    // Host ownership for a pending WCCUPDA2 stream. Admission validates every row
    // before the native startup scan can mutate a restored world.
    class StartupUpdateSession final : public DatabaseUpdateOpeningRuntime,
                                       public DatabaseUpdatePollingRuntime,
                                       public DatabaseUpdateDispatchRuntime,
                                       public AutomaticUpdatePoller
    {
        public:
            explicit StartupUpdateSession(WorldRuntime &world);

            bool pending() const
            {
                return !datPath_.empty();
            }

            bool active() const
            {
                return state_.automatic != 0;
            }

            bool checkBeginUpdating(std::string_view path, bool fromDataDirectory);
            void pollByConfiguredMode();
            void pollBySuppliedPeriod(std::int32_t period, std::int32_t baseTicks);
            void pollAutomaticUpdate() override;
            void drainAfterPreload();

        private:
            int currentUser() const override
            {
                return 0;
            }

            void append(std::string_view text) override
            {
                output_.append(text);
            }

            void tell_user(int) override
            {
            }

            void clrprf() override
            {
                output_.clear();
            }

            int accessUpdateFile(const char *path) override;
            void getUpdateFileTime(const char *path, std::uint16_t *time, std::uint16_t *date) override;
            void countUpdateFile(const char *path) override;

            std::int32_t updateFileByteCount() const override
            {
                return fileBytes_;
            }

            const char *formatUpdateFileSize(std::int32_t bytes) override;
            const char *formatUpdateFileTime(std::uint16_t time) override;
            const char *formatUpdateFileDate(std::uint16_t date) override;
            void printUpdateFileInfo(const char *path, const char *date, const char *time, const char *size) override;
            void formatUpdateFoundNotice(char *destination, const char *date, const char *time,
                                         const char *size) override;
            void showUpdateStatus(const char *title, const char *message) override;
            void *openUpdateDatabase(const char *path, std::uint16_t capacity, void *owner) override;
            void selectUpdateDatabase(void *handle) override;
            bool acquireLastUpdateRecord() override;
            void resetSelection() override;
            void closeUpdateDatabase(void *handle) override;
            void beginUpdatePolling(int) override;
            bool acquireNextUpdateRecord(std::uint32_t *key) override;
            const void *currentUpdateRecordBuffer(void *handle) override;
            void applyUpdateRecord(const void *record) override;
            void diagnosticPhase(int phase) override;
            void stopPolling(int) override;
            void setCurrentUserSubstate(std::int32_t) override;
            void loadMonsterQuickReferences() override;
            void scheduleMonsterQuickReferenceReload(std::int32_t delay) override;
            void beginLimitedItemRefresh(char) override;
            void databaseUpdateProbe() override;
            void showStatus(std::string_view title, std::string_view message) override;
            void saveKnownMonsterBuffer(std::uint32_t) override;

            TextBlockRecord *acquireTextBlockBuffer() override;
            void releaseTextBlockBuffer(TextBlockRecord *record) override;
            RaceRecord *raceForUpdate(std::uint32_t) override;
            ClassRecord *classForUpdate(std::uint32_t) override;
            RoomRecord *roomForUpdate(std::uint32_t, std::uint32_t) override;
            ShopRecord *shopForUpdate(std::uint32_t) override;
            ItemRecord *itemForUpdate(std::uint32_t) override;
            SpellRecord *spellForUpdate(std::uint32_t) override;
            KnownMonsterRecord *knownMonsterForUpdate(std::uint32_t) override;
            MessageRecord *messageForUpdate(std::uint32_t number) override;
            std::uint16_t acquireUpdateTarget(void *, void *, int, int, int) override;
            void clearActionBuffer(void *, std::size_t) override;
            void copyActionName(char *, const char *) override;
            std::uint16_t sameActionName(const char *, const char *) override;
            void beginUpdateLog() override;
            void appendUpdateLog(const char *) override;
            void endUpdateLog() override;
#define DECLARE_UNSUPPORTED(Name, Type)                                                                                \
    void insert##Name(const Type *) override;                                                                          \
    void update##Name(const Type *, Type *) override;
            DECLARE_UNSUPPORTED(Race, RaceRecord)
            DECLARE_UNSUPPORTED(Class, ClassRecord)
            DECLARE_UNSUPPORTED(Room, RoomRecord)
            DECLARE_UNSUPPORTED(Shop, ShopRecord)
            DECLARE_UNSUPPORTED(Item, ItemRecord)
            DECLARE_UNSUPPORTED(Spell, SpellRecord)
            DECLARE_UNSUPPORTED(KnownMonster, KnownMonsterRecord)
#undef DECLARE_UNSUPPORTED
            void insertMessage(const MessageRecord *) override;
            void updateMessage(const MessageRecord *, MessageRecord *) override;
            void insertTextBlock(const TextBlockRecord *) override;
            void updateTextBlock(const TextBlockRecord *, const TextBlockRecord *) override;
            void insertAction(const ActionRecord *) override;
            void updateAction(const ActionRecord *, const ActionRecord *) override;

            WorldRuntime &world_;
            std::filesystem::path datPath_;
            std::vector<UpdateImportRecord> rows_;
            UpdateImportRecord borrowed_{};
            DatabaseUpdatePollingState state_{};
            DatabaseUpdateDispatchBindings bindings_{};
            AutomaticUpdateThrottle throttle_{};
            DatabaseUpdateProgress progress_{};
            std::vector<void *> selections_;
            std::string output_, sizeText_, timeText_, dateText_;
            std::int32_t fileBytes_ = 0;
            bool opened_ = false;
    };
} // namespace wccmmud::runtime
