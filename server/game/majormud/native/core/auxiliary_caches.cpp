#include "auxiliary_caches.hpp"

#include <array>
#include <cctype>
#include <cstring>
#include <stdexcept>

namespace wccmmud
{
    namespace
    {

#pragma pack(push, 1)

        struct BankbookKey
        {
                char bbsName[32]{};
                std::uint32_t shopNumber = 0;
        };

#pragma pack(pop)
        static_assert(sizeof(BankbookKey) == 0x24);

        template <std::size_t N> void copy_text(char (&destination)[N], const char *source)
        {
            std::memset(destination, 0, N);
            if (!source)
            {
                return;
            }
            std::strncpy(destination, source, N - 1);
        }

        BankbookKey bankbook_key(const char *name, std::uint32_t shopNumber)
        {
            BankbookKey key{};
            copy_text(key.bbsName, name);
            key.shopNumber = shopNumber;
            return key;
        }

        // 0043304b..00433078 first stores shopNumber at byte 32, then strcpy writes
        // from the full bankbook record into that 36-byte local. A name without a NUL
        // in its 30-byte field can therefore copy the two following bytes and alter
        // the local key's shop-number bytes. Bound the modeled key to its 36 bytes;
        // a native strcpy that runs farther also corrupts the stack frame.
        BankbookKey bankbook_save_key(const BankbookRecord &record)
        {
            BankbookKey key{};
            key.shopNumber = record.shopNumber;
            const auto *source = reinterpret_cast<const std::uint8_t *>(&record);
            auto *destination = reinterpret_cast<std::uint8_t *>(&key);
            for (std::size_t index = 0; index < sizeof key; ++index)
            {
                destination[index] = source[index];
                if (source[index] == 0)
                {
                    break;
                }
            }
            return key;
        }

        // 00433114..00433138 uses the same zero/local-DWORD/strcpy order with a
        // caller string. For strings up to 35 bytes, retain the exact 36 key bytes.
        BankbookKey bankbook_load_key(const char *name, std::uint32_t shopNumber)
        {
            BankbookKey key{};
            key.shopNumber = shopNumber;
            auto *destination = reinterpret_cast<std::uint8_t *>(&key);
            for (std::size_t index = 0; index < sizeof key; ++index)
            {
                destination[index] = static_cast<std::uint8_t>(name[index]);
                if (name[index] == '\0')
                {
                    break;
                }
            }
            return key;
        }

        // On a load miss, 0043315E..0043317E clears the record, then strcpy starts
        // at byte zero before the shop/cash/loan fields are written. The 30-byte name
        // field is not a copy bound in the stock DLL.
        void copy_bankbook_miss_name(BankbookRecord &record, const char *name)
        {
            auto *destination = reinterpret_cast<std::uint8_t *>(&record);
            for (std::size_t index = 0; index < sizeof record; ++index)
            {
                destination[index] = static_cast<std::uint8_t>(name[index]);
                if (name[index] == '\0')
                {
                    break;
                }
            }
        }

        std::uint32_t checked_maximum(std::uint32_t maximum)
        {
            if (maximum == 0 || maximum > 32767)
            {
                throw std::invalid_argument("cache maximum must be 1..32767");
            }
            return maximum;
        }

    } // namespace

    BankbookCache::BankbookCache(std::uint32_t maximumSlotIndex, RecordDatabase &database, CacheWriteStatistics &writes,
                                 TextPrimitives &text)
        : maximum_(checked_maximum(maximumSlotIndex)), database_(database), writes_(writes), text_(text),
          slots_(static_cast<std::size_t>(maximum_) + 1)
    {
    }

    // 00432FFB: local WGS ptrblok computes the address from the low-WORD slot
    // without checking block capacity. Cache mutations below retain their guard.
    BankbookRecord *BankbookCache::mem_get_bankbook(std::uint16_t slot)
    {
        const auto base = reinterpret_cast<std::uintptr_t>(slots_.data());
        return reinterpret_cast<BankbookRecord *>(base + std::uintptr_t(slot) * sizeof(BankbookRecord));
    }

    // 004315db.
    void BankbookCache::clear_bankbook(std::uint16_t slot)
    {
        auto *record = slot < slots_.size() ? mem_get_bankbook(slot) : nullptr;
        if (record)
        {
            std::memset(record, 0, sizeof *record);
        }
        else
        {
            database_.shocst("Error with Bankbook", "Bankbook NULL");
        }
    }

    // 0043174a.
    void BankbookCache::clear_bankbooks_to_null()
    {
        clear_bankbooks_to_null(static_cast<std::int32_t>(maximum_));
    }

    void BankbookCache::clear_bankbooks_to_null(const std::int32_t &maximum)
    {
        clear_native_cache_slots(maximum, [this](std::uint16_t slot) { clear_bankbook(slot); });
    }

    // 00433013.
    bool BankbookCache::save_bankbook_from_buffer(std::uint16_t slot)
    {
        auto &record = slots_.at(slot);
        if (record.shopNumber == 0 || record.bbsName[0] == '\0' || record.dirty == 0)
        {
            return false;
        }
        record.dirty = 0;
        database_.dfaSetBlk(RecordTable::bankbook);
        const auto key = bankbook_save_key(record);
        ++writes_.attempts;
        if (database_.dfaQuery(&key, sizeof key, 0, 0x37))
        {
            const auto position = database_.dfaAbs();
            database_.dfaGetAbsLock(nullptr, position, 0, 0);
            if (!database_.dfaUpdateDup(&record, sizeof record))
            {
                database_.internal_error("Failupdbankb", -1);
            }
        }
        else if (!database_.dfaInsertDup(&record, sizeof record))
        {
            database_.internal_error("Failinsbankb", -1);
        }
        database_.dfaRstBlk();
        return true;
    }

    // 004330e3: a missing database row becomes a valid zero-balance cache record.
    BankbookRecord *BankbookCache::load_bankbook_into_buffer(const char *bbsName, std::uint32_t shopNumber,
                                                             std::uint16_t slot)
    {
        auto &record = slots_.at(slot);
        if (record.shopNumber != 0)
        {
            --statistics.occupied;
        }
        database_.dfaSetBlk(RecordTable::bankbook);
        const auto key = bankbook_load_key(bbsName, shopNumber);
        if (database_.dfaAcqLock(&record, sizeof record, &key, sizeof key, 0, 5, 0))
        {
            ++statistics.occupied;
        }
        else
        {
            std::memset(&record, 0, sizeof record);
            copy_bankbook_miss_name(record, bbsName);
            record.shopNumber = shopNumber;
        }
        database_.dfaRstBlk();
        return &record;
    }

    // 00433190. The modulo uses the configured maximum index, not slot count.
    BankbookRecord *BankbookCache::get_bankbook_data(const char *bbsName, std::uint32_t shopNumber)
    {
        const std::uint32_t first = shopNumber % maximum_;
        std::uint32_t empty = UINT32_MAX;
        for (std::uint32_t slot = first; slot <= maximum_ && empty == UINT32_MAX; ++slot)
        {
            auto &record = slots_[slot];
            if (record.shopNumber == shopNumber && text_.sameas(record.bbsName, bbsName) != 0)
            {
                lastUsedSlot = slot;
                ++statistics.hits;
                return &record;
            }
            if (record.shopNumber == 0 && record.bbsName[0] == '\0')
            {
                empty = slot;
            }
        }
        ++statistics.misses;
        std::uint32_t replacement = empty == UINT32_MAX ? first : empty;
        if (replacement == lastUsedSlot && ++replacement > maximum_)
        {
            replacement = first;
        }
        save_bankbook_from_buffer(static_cast<std::uint16_t>(replacement));
        auto *record = load_bankbook_into_buffer(bbsName, shopNumber, static_cast<std::uint16_t>(replacement));
        if (record)
        {
            lastUsedSlot = replacement;
        }
        if (maximumAccountBalance != 0 && record->cash > maximumAccountBalance)
        {
            record->cash = maximumAccountBalance;
        }
        return record;
    }

    void BankbookCache::save_all_bankbooks()
    {
        for (std::uint32_t slot = 0; slot <= maximum_; ++slot)
        {
            save_bankbook_from_buffer(static_cast<std::uint16_t>(slot));
        }
    }

    // Shared record walk used by 00433378 and 00433462. Operation 9 seeks the
    // first composite key at or after {account, 0}; operation 8 advances from the
    // current {account, shop} key. Both DLL loops stop after thirty records.
    void BankbookCache::visit_user_bankbooks(const char *bbsName,
                                             const std::function<void(const BankbookRecord &)> &visitor)
    {
        if (!bbsName)
        {
            return;
        }
        save_all_bankbooks();
        BankbookRecord work{};
        auto key = bankbook_key(bbsName, 0);
        database_.dfaSetBlk(RecordTable::bankbook);
        bool found = database_.dfaAcqLock(&work, sizeof work, &key, sizeof key, 0, 9, 0);
        int visited = 0;
        while (found && visited < 30 && text_.sameas(work.bbsName, bbsName) != 0)
        {
            ++visited;
            visitor(work);
            key.shopNumber = work.shopNumber;
            found = database_.dfaAcqLock(&work, sizeof work, &key, sizeof key, 0, 8, 0);
        }
        database_.dfaRstBlk();
    }

    // 00433292: delete at most thirty records for one BBS account and invalidate
    // matching cached balances without evicting their keys.
    void BankbookCache::delete_users_bankbooks(const char *bbsName)
    {
        if (!bbsName)
        {
            return;
        }
        BankbookRecord work{};
        const auto key = bankbook_key(bbsName, 0);
        database_.dfaSetBlk(RecordTable::bankbook);
        bool found = database_.dfaAcqLock(&work, sizeof work, &key, sizeof key, 0, 9, 0);
        int deleted = 0;
        while (found && deleted < 30)
        {
            if (text_.sameas(work.bbsName, bbsName) == 0)
            {
                break;
            }
            ++deleted;
            for (auto &cached : slots_)
            {
                if (cached.shopNumber == work.shopNumber && text_.sameas(cached.bbsName, work.bbsName) != 0)
                {
                    cached.cash = 0;
                    cached.loanBalance = 0;
                    cached.dirty = 0;
                }
            }
            database_.dfaDelete();
            found = database_.dfaAcqLock(&work, sizeof work, &key, sizeof key, 0, 9, 0);
        }
        database_.dfaRstBlk();
    }

    // 00433279.
    void remove_users_bankbooks(int user, PlayerRecords &players, BankbookCache &bankbooks)
    {
        if (auto *player = players.get_player(user))
        {
            bankbooks.delete_users_bankbooks(player->bbsName);
        }
    }

    GangCache::GangCache(std::uint32_t maximumSlotIndex, RecordDatabase &database, CacheWriteStatistics &writes,
                         TextPrimitives &text)
        : maximum_(checked_maximum(maximumSlotIndex)), database_(database), writes_(writes), text_(text),
          slots_(static_cast<std::size_t>(maximum_) + 1)
    {
    }

    // 004337FC: preserve the unchecked WGS ptrblok pointer return; internal
    // mutation still uses the owned-cache bounds check.
    GangRecord *GangCache::mem_get_gang(std::uint16_t slot)
    {
        const auto base = reinterpret_cast<std::uintptr_t>(slots_.data());
        return reinterpret_cast<GangRecord *>(base + std::uintptr_t(slot) * sizeof(GangRecord));
    }

    // 00431644.
    void GangCache::clear_gang(std::uint16_t slot)
    {
        auto *record = slot < slots_.size() ? mem_get_gang(slot) : nullptr;
        if (record)
        {
            std::memset(record, 0, sizeof *record);
        }
        else
        {
            database_.shocst("Error with Gang", "Gang NULL");
        }
    }

    // 00431778.
    void GangCache::clear_gangs_to_null()
    {
        clear_gangs_to_null(static_cast<std::int32_t>(maximum_));
    }

    void GangCache::clear_gangs_to_null(const std::int32_t &maximum)
    {
        clear_native_cache_slots(maximum, [this](std::uint16_t slot) { clear_gang(slot); });
    }

    // 00433814.
    bool GangCache::save_gang_from_buffer(std::uint16_t slot)
    {
        auto &record = slots_.at(slot);
        if (record.keyName[0] == '\0' || record.dirty == 0)
        {
            return false;
        }
        record.dirty = 0;
        database_.dfaSetBlk(RecordTable::gang);
        ++writes_.attempts;
        if (database_.dfaQuery(&record, 20, 0, 0x37))
        {
            const auto position = database_.dfaAbs();
            database_.dfaGetAbsLock(nullptr, position, 0, 0);
            if (!database_.dfaUpdateDup(&record, sizeof record))
            {
                database_.internal_error("Failupdgang", -1);
            }
        }
        else if (!database_.dfaInsertDup(&record, sizeof record))
        {
            database_.internal_error("Failinsgang", -1);
        }
        database_.dfaRstBlk();
        return true;
    }

    // 004338b1: unlike most cache families, a failed load does not repair the
    // occupancy count and returns null after restoring the selected block.
    GangRecord *GangCache::load_gang_into_buffer(const char *uppercaseKey, std::uint16_t slot)
    {
        auto &record = slots_.at(slot);
        if (record.keyName[0] != '\0')
        {
            --statistics.occupied;
        }
        database_.dfaSetBlk(RecordTable::gang);
        const bool found = database_.dfaAcqLock(&record, sizeof record, uppercaseKey, 20, 0, 5, 0);
        if (found)
        {
            ++statistics.occupied;
        }
        database_.dfaRstBlk();
        return found ? &record : nullptr;
    }

    // 0043390a.
    GangRecord *GangCache::get_gang_data(const char *name)
    {
        std::array<char, 20> key{};
        if (name)
        {
            for (std::size_t i = 0; i < 19 && name[i] != '\0'; ++i)
            {
                key[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[i])));
            }
        }
        std::uint32_t empty = UINT32_MAX;
        for (std::uint32_t slot = 0; slot <= maximum_ && empty == UINT32_MAX; ++slot)
        {
            auto &record = slots_[slot];
            if (text_.sameas(record.keyName, key.data()) != 0)
            {
                lastUsedSlot = slot;
                ++statistics.hits;
                return &record;
            }
            if (record.keyName[0] == '\0')
            {
                empty = slot;
            }
        }
        ++statistics.misses;
        std::uint32_t replacement = empty == UINT32_MAX ? 0 : empty;
        if (replacement == lastUsedSlot && ++replacement > maximum_)
        {
            replacement = 0;
        }
        lastUsedSlot = replacement;
        save_gang_from_buffer(static_cast<std::uint16_t>(replacement));
        return load_gang_into_buffer(key.data(), static_cast<std::uint16_t>(replacement));
    }

    void GangCache::save_all_gangs()
    {
        for (std::uint32_t slot = 0; slot <= maximum_; ++slot)
        {
            save_gang_from_buffer(static_cast<std::uint16_t>(slot));
        }
    }

    // 004339dc's key-1 operation 12 begins the experience-sorted traversal. The
    // native loop examines at most 200 records and excludes flag bits 0 and 2.
    std::size_t GangCache::visit_top_gangs(int requested, const std::function<void(const GangRecord &, int)> &visitor,
                                           const std::function<void()> &noRows, bool flushCache)
    {
        if (flushCache)
        {
            save_all_gangs();
        }
        GangRecord work{};
        database_.dfaSetBlk(RecordTable::gang);
        bool found = database_.dfaAcqLock(&work, sizeof work, nullptr, 0, 1, 0x0c, 0);
        int displayed = 0;
        int examined = 0;
        while (found && displayed < requested && examined < 200)
        {
            ++examined;
            if ((work.flagsAt50 & 0x05u) == 0)
            {
                ++displayed;
                visitor(work, displayed);
            }
            found = database_.dfaQueryNextPosition(0x38);
            if (found)
            {
                const auto position = database_.dfaAbs();
                database_.dfaGetAbsLock(&work, position, 1, 0);
            }
        }
        // 00433ac2..00433adf: the empty report is emitted before restoring the
        // selected database, just like ordinary row callbacks above.
        if (displayed == 0 && noRows)
        {
            noRows();
        }
        database_.dfaRstBlk();
        return static_cast<std::size_t>(displayed);
    }

} // namespace wccmmud
