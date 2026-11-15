#pragma once

#include "record_caches.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace wccmmud
{

    class BankbookCache
    {
        public:
            BankbookCache(std::uint32_t maximumSlotIndex, RecordDatabase &database, CacheWriteStatistics &writes,
                          TextPrimitives &text);

            CacheStatistics statistics;
            // Native PE global 00482168 begins at -1.
            std::uint32_t lastUsedSlot = 0xffffffffu;
            std::uint32_t maximumAccountBalance = 0; // DLL 004906cc; zero disables cap

            BankbookRecord *mem_get_bankbook(std::uint16_t slot);

            std::uint32_t maximumSlotIndex() const
            {
                return maximum_;
            }

            void clear_bankbook(std::uint16_t slot);
            void clear_bankbooks_to_null();
            void clear_bankbooks_to_null(const std::int32_t &maximum);
            bool save_bankbook_from_buffer(std::uint16_t slot);
            BankbookRecord *load_bankbook_into_buffer(const char *bbsName, std::uint32_t shopNumber,
                                                      std::uint16_t slot);
            BankbookRecord *get_bankbook_data(const char *bbsName, std::uint32_t shopNumber);
            void save_all_bankbooks();
            void visit_user_bankbooks(const char *bbsName, const std::function<void(const BankbookRecord &)> &visitor);
            void delete_users_bankbooks(const char *bbsName);

        private:
            std::uint32_t maximum_;
            RecordDatabase &database_;
            CacheWriteStatistics &writes_;
            TextPrimitives &text_;
            std::vector<BankbookRecord> slots_;
    };

    void remove_users_bankbooks(int user, PlayerRecords &players, BankbookCache &bankbooks);

    class GangCache
    {
        public:
            GangCache(std::uint32_t maximumSlotIndex, RecordDatabase &database, CacheWriteStatistics &writes,
                      TextPrimitives &text);

            CacheStatistics statistics;
            // Native PE global 00482174 begins at -1.
            std::uint32_t lastUsedSlot = 0xffffffffu;

            GangRecord *mem_get_gang(std::uint16_t slot);

            std::uint32_t maximumSlotIndex() const
            {
                return maximum_;
            }

            void clear_gang(std::uint16_t slot);
            void clear_gangs_to_null();
            void clear_gangs_to_null(const std::int32_t &maximum);
            bool save_gang_from_buffer(std::uint16_t slot);
            GangRecord *load_gang_into_buffer(const char *uppercaseKey, std::uint16_t slot);
            GangRecord *get_gang_data(const char *name);
            void save_all_gangs();
            std::size_t visit_top_gangs(int requested, const std::function<void(const GangRecord &, int)> &visitor,
                                        const std::function<void()> &noRows = {}, bool flushCache = true);

        private:
            std::uint32_t maximum_;
            RecordDatabase &database_;
            CacheWriteStatistics &writes_;
            TextPrimitives &text_;
            std::vector<GangRecord> slots_;
    };

} // namespace wccmmud
