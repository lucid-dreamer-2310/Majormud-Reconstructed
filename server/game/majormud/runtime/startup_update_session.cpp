#include "startup_update_session.hpp"

#include "monster_quickreferences.hpp"
#include "native_dependency.hpp"
#include "update_logical_source.hpp"
#include "world_runtime.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <set>
#include <stdexcept>

namespace wccmmud::runtime
{
    namespace
    {
        std::uint32_t dword(const std::uint8_t *p)
        {
            return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) |
                   (std::uint32_t(p[3]) << 24);
        }

        [[noreturn]] void unsupported()
        {
            throw NativeDependencyError("Pending update record kind has no host import binding");
        }

        class UpdateQuickReferences final : public MonsterQuickReferenceStore
        {
            public:
                explicit UpdateQuickReferences(WorldRuntime &world) : world_(world)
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

                bool stepKnownMonster(KnownMonsterRecord &row, std::uint16_t op) override
                {
                    return world_.dfaStepLock(&row, sizeof row, op, 0);
                }

                void resetSelectedTable() override
                {
                    world_.dfaRstBlk();
                }

            private:
                WorldRuntime &world_;
        };
    } // namespace

    StartupUpdateSession::StartupUpdateSession(WorldRuntime &world) : world_(world)
    {
        for (const auto &candidate : {std::filesystem::path("wccupda2.dat"), world.data.directory() / "wccupda2.dat"})
        {
            if (std::filesystem::exists(candidate))
            {
                datPath_ = std::filesystem::absolute(candidate).lexically_normal();
                break;
            }
        }
        if (datPath_.empty())
        {
            return;
        }
        auto sidecar = datPath_;
        sidecar.replace_extension(".upd");
        std::string error;
        if (!loadUpdateLogicalSource(datPath_, sidecar, rows_, error))
        {
            throw NativeDependencyError("Pending WCCUPDA2.DAT source: " + error);
        }
        // Admission is a standalone-host transaction boundary. The DLL itself
        // accepts more record kinds; the unbound host routes must stay explicit.
        std::set<std::uint32_t> keys;
        for (const auto &row : rows_)
        {
            const auto key = dword(row.bytes.data());
            if (key == 0 || key > 0x7fffffff || !keys.insert(key).second)
            {
                throw NativeDependencyError("Pending WCCUPDA2 key is unsupported");
            }
            const auto kind = row.bytes[4];
            if (kind == 255)
            {
                continue;
            }
            if (kind != 8)
            {
                throw NativeDependencyError("Pending WCCUPDA2 record kind is unbound");
            }
            const auto *message = reinterpret_cast<const MessageRecord *>(row.bytes.data() + 8);
            const auto number = dword(row.bytes.data() + 8);
            if (!number)
            {
                throw NativeDependencyError("Pending WCCUPDA2 message number is zero");
            }
            if (!std::memchr(message->line1, 0, sizeof message->line1) ||
                !std::memchr(message->line2, 0, sizeof message->line2) ||
                !std::memchr(message->line3, 0, sizeof message->line3))
            {
                throw NativeDependencyError("Pending WCCUPDA2 message string is unterminated");
            }
        }
        std::sort(rows_.begin(), rows_.end(),
                  [](const auto &a, const auto &b) { return dword(a.bytes.data()) < dword(b.bytes.data()); });
    }

    bool StartupUpdateSession::checkBeginUpdating(std::string_view path, bool fromDataDirectory)
    {
        if (datPath_.empty())
        {
            return false;
        }
        const auto requested =
            std::filesystem::absolute(fromDataDirectory ? world_.data.directory() / std::filesystem::path(path)
                                                        : std::filesystem::path(path))
                .lexically_normal();
        if (requested != datPath_)
        {
            return false;
        }
        const auto encoded = datPath_.string();
        return check_begin_updating(encoded.c_str(), state_, static_cast<DatabaseUpdateOpeningRuntime &>(*this));
    }

    void StartupUpdateSession::pollByConfiguredMode()
    {
        pollBySuppliedPeriod(0, world_.polling.savePeriodBase);
    }

    void StartupUpdateSession::pollBySuppliedPeriod(std::int32_t period, std::int32_t baseTicks)
    {
        throttle_.updateActive = state_.automatic != 0;
        throttle_.mode = state_.modeAt4906C1;
        throttle_.baseTicks = baseTicks;
        poll_automatic_update_by_mode(throttle_, period, *this);
    }

    void StartupUpdateSession::pollAutomaticUpdate()
    {
        automatic_update_polling_routine(state_, static_cast<DatabaseUpdatePollingRuntime &>(*this));
        throttle_.updateActive = state_.automatic != 0;
    }

    void StartupUpdateSession::drainAfterPreload()
    {
        // The standalone host admits users only after EOF. Default native mode
        // still executes one poll per callback, including its distinct EOF poll.
        for (std::size_t i = 0; active() && i <= rows_.size(); ++i)
        {
            pollByConfiguredMode();
        }
        if (active())
        {
            throw NativeDependencyError("Pending WCCUPDA2 did not reach EOF");
        }
    }

    int StartupUpdateSession::accessUpdateFile(const char *path)
    {
        return std::filesystem::exists(std::filesystem::path(path)) ? 0 : -1;
    }

    void StartupUpdateSession::getUpdateFileTime(const char *path, std::uint16_t *time, std::uint16_t *date)
    {
        *time = *date = 0;
#ifdef _WIN32
        WIN32_FILE_ATTRIBUTE_DATA info{};
        if (GetFileAttributesExW(std::filesystem::path(path).c_str(), GetFileExInfoStandard, &info))
        {
            FILETIME local{};
            if (FileTimeToLocalFileTime(&info.ftLastWriteTime, &local))
            {
                FileTimeToDosDateTime(&local, date, time);
            }
        }
#else
        (void)path;
#endif
    }

    void StartupUpdateSession::countUpdateFile(const char *path)
    {
        const auto bytes = std::filesystem::file_size(std::filesystem::path(path));
        if (bytes > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max()))
        {
            throw NativeDependencyError("Pending WCCUPDA2 exceeds signed file count");
        }
        fileBytes_ = static_cast<std::int32_t>(bytes);
    }

    const char *StartupUpdateSession::formatUpdateFileSize(std::int32_t bytes)
    {
        sizeText_ = std::to_string(bytes);
        return sizeText_.c_str();
    }

    const char *StartupUpdateSession::formatUpdateFileTime(std::uint16_t time)
    {
        char text[16];
        std::snprintf(text, sizeof text, "%02u:%02u:%02u", (time >> 11) & 31, (time >> 5) & 63, (time & 31) * 2);
        timeText_ = text;
        return timeText_.c_str();
    }

    const char *StartupUpdateSession::formatUpdateFileDate(std::uint16_t date)
    {
        char text[16];
        std::snprintf(text, sizeof text, "%02u/%02u/%02u", (date >> 5) & 15, date & 31, ((date >> 9) + 80) % 100);
        dateText_ = text;
        return dateText_.c_str();
    }

    void StartupUpdateSession::printUpdateFileInfo(const char *, const char *, const char *, const char *)
    {
        unsupported();
    }

    void StartupUpdateSession::formatUpdateFoundNotice(char *destination, const char *date, const char *time,
                                                       const char *size)
    {
        std::sprintf(destination, "%8.8s %8.8s (%s)", date, time, size);
    }

    void StartupUpdateSession::showUpdateStatus(const char *title, const char *message)
    {
        world_.shocst(title, message);
    }

    void *StartupUpdateSession::openUpdateDatabase(const char *path, std::uint16_t capacity, void *owner)
    {
        if (capacity != 0x7f0 || owner || std::filesystem::path(path) != datPath_)
        {
            unsupported();
        }
        opened_ = true;
        selections_.push_back(this); // dfaOpen selects before the explicit select.
        return this;
    }

    void StartupUpdateSession::selectUpdateDatabase(void *handle)
    {
        if (handle != this || !opened_)
        {
            unsupported();
        }
        selections_.push_back(handle);
    }

    bool StartupUpdateSession::acquireLastUpdateRecord()
    {
        return !rows_.empty();
    }

    void StartupUpdateSession::resetSelection()
    {
        if (selections_.empty())
        {
            unsupported();
        }
        selections_.pop_back();
    }

    void StartupUpdateSession::closeUpdateDatabase(void *handle)
    {
        if (handle != this || !opened_)
        {
            unsupported();
        }
        opened_ = false;
    }

    void StartupUpdateSession::beginUpdatePolling(int)
    {
        unsupported();
    }

    bool StartupUpdateSession::acquireNextUpdateRecord(std::uint32_t *key)
    {
        if (!opened_ || selections_.empty() || selections_.back() != this)
        {
            unsupported();
        }
        const auto found = std::upper_bound(rows_.begin(), rows_.end(), *key,
                                            [](std::uint32_t value, const UpdateImportRecord &row)
                                            { return value < dword(row.bytes.data()); });
        if (found == rows_.end())
        {
            return false;
        }
        borrowed_ = *found;
        return true;
    }

    const void *StartupUpdateSession::currentUpdateRecordBuffer(void *handle)
    {
        if (handle != this || !opened_)
        {
            unsupported();
        }
        return &borrowed_;
    }

    void StartupUpdateSession::applyUpdateRecord(const void *record)
    {
        if (record != &borrowed_)
        {
            unsupported();
        }
        progress_.silent = state_.automatic != 0;
        dispatch_database_update_record(&borrowed_, state_, bindings_,
                                        static_cast<DatabaseUpdateDispatchRuntime &>(*this));
    }

    void StartupUpdateSession::diagnosticPhase(int phase)
    {
        world_.diagnosticDisplay.previousValue = phase;
    }

    void StartupUpdateSession::stopPolling(int)
    {
        unsupported();
    }

    void StartupUpdateSession::setCurrentUserSubstate(std::int32_t)
    {
        unsupported();
    }

    void StartupUpdateSession::loadMonsterQuickReferences()
    {
        UpdateQuickReferences refs(world_);
        load_monster_quickreferences(world_.monsterQuickReferences, refs);
    }

    void StartupUpdateSession::scheduleMonsterQuickReferenceReload(std::int32_t delay)
    {
        if (delay != 60)
        {
            unsupported();
        }
        // TODO: Bind the exact WG private timer; startup reload already ran here.
    }

    void StartupUpdateSession::beginLimitedItemRefresh(char)
    {
        unsupported();
    }

    void StartupUpdateSession::databaseUpdateProbe()
    {
    }

    void StartupUpdateSession::showStatus(std::string_view title, std::string_view message)
    {
        world_.shocst(title, message);
    }

    void StartupUpdateSession::saveKnownMonsterBuffer(std::uint32_t)
    {
        unsupported();
    }

    TextBlockRecord *StartupUpdateSession::acquireTextBlockBuffer()
    {
        return acquire_text_block_buffer(world_.textBuffers);
    }

    void StartupUpdateSession::releaseTextBlockBuffer(TextBlockRecord *record)
    {
        release_text_block_buffer(record, world_.textBuffers);
    }

#define UNSUPPORTED_GETTER(Type, Name)                                                                                 \
    Type *StartupUpdateSession::Name(std::uint32_t)                                                                    \
    {                                                                                                                  \
        unsupported();                                                                                                 \
    }
    UNSUPPORTED_GETTER(RaceRecord, raceForUpdate)
    UNSUPPORTED_GETTER(ClassRecord, classForUpdate)
    UNSUPPORTED_GETTER(ShopRecord, shopForUpdate)
    UNSUPPORTED_GETTER(ItemRecord, itemForUpdate)
    UNSUPPORTED_GETTER(SpellRecord, spellForUpdate)
    UNSUPPORTED_GETTER(KnownMonsterRecord, knownMonsterForUpdate)
#undef UNSUPPORTED_GETTER

    RoomRecord *StartupUpdateSession::roomForUpdate(std::uint32_t, std::uint32_t)
    {
        unsupported();
    }

    MessageRecord *StartupUpdateSession::messageForUpdate(std::uint32_t number)
    {
        return world_.messages.get_message_data(number);
    }

    std::uint16_t StartupUpdateSession::acquireUpdateTarget(void *, void *, int, int, int)
    {
        unsupported();
    }

    void StartupUpdateSession::clearActionBuffer(void *, std::size_t)
    {
        unsupported();
    }

    void StartupUpdateSession::copyActionName(char *, const char *)
    {
        unsupported();
    }

    std::uint16_t StartupUpdateSession::sameActionName(const char *, const char *)
    {
        unsupported();
    }

    void StartupUpdateSession::beginUpdateLog()
    {
        unsupported();
    }

    void StartupUpdateSession::appendUpdateLog(const char *)
    {
        unsupported();
    }

    void StartupUpdateSession::endUpdateLog()
    {
        unsupported();
    }

#define UNSUPPORTED_IMPORT(Name, Type)                                                                                 \
    void StartupUpdateSession::insert##Name(const Type *)                                                              \
    {                                                                                                                  \
        unsupported();                                                                                                 \
    }                                                                                                                  \
    void StartupUpdateSession::update##Name(const Type *, Type *)                                                      \
    {                                                                                                                  \
        unsupported();                                                                                                 \
    }
    UNSUPPORTED_IMPORT(Race, RaceRecord)
    UNSUPPORTED_IMPORT(Class, ClassRecord)
    UNSUPPORTED_IMPORT(Room, RoomRecord)
    UNSUPPORTED_IMPORT(Shop, ShopRecord)
    UNSUPPORTED_IMPORT(Item, ItemRecord)
    UNSUPPORTED_IMPORT(Spell, SpellRecord)
    UNSUPPORTED_IMPORT(KnownMonster, KnownMonsterRecord)
#undef UNSUPPORTED_IMPORT

    void StartupUpdateSession::insertMessage(const MessageRecord *incoming)
    {
        insert_message_for_import(incoming, world_, progress_, static_cast<DatabaseUpdateDispatchRuntime &>(*this));
    }

    void StartupUpdateSession::updateMessage(const MessageRecord *incoming, MessageRecord *existing)
    {
        update_message_record_for_import(incoming, existing, progress_,
                                         static_cast<DatabaseUpdateDispatchRuntime &>(*this));
    }

    void StartupUpdateSession::insertTextBlock(const TextBlockRecord *)
    {
        unsupported();
    }

    void StartupUpdateSession::updateTextBlock(const TextBlockRecord *, const TextBlockRecord *)
    {
        unsupported();
    }

    void StartupUpdateSession::insertAction(const ActionRecord *)
    {
        unsupported();
    }

    void StartupUpdateSession::updateAction(const ActionRecord *, const ActionRecord *)
    {
        unsupported();
    }
} // namespace wccmmud::runtime
