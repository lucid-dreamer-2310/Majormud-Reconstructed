#pragma once

#include "record_caches.hpp"

#include <cstddef>
#include <functional>
#include <cstdint>
#include <string>
#include <vector>

namespace wccmmud::runtime
{

    class WorldRuntime;
    struct PlayerCommandHost;

    // A local-host WCCUSER2 player-table boundary. WorldRuntime still owns the
    // selected-block stack for every table; this bridge supplies the stored-player
    // index and cursor which its converted world database does not contain.
    class StoredPlayerTable final : public RecordDatabase
    {
        public:
            StoredPlayerTable(WorldRuntime &world, PlayerCommandHost &host,
                              std::function<void(std::string_view, int)> errorHandler = {});

            void dfaSetBlk(RecordTable table) override;
            void dfaRstBlk() override;
            bool dfaQuery(const void *key, std::size_t keyBytes, int keyNumber, int operation) override;
            bool dfaQueryNextPosition(int operation) override;
            bool dfaStepLock(void *record, std::size_t recordBytes, int operation, int lock) override;
            bool dfaAcqLock(void *record, std::size_t recordBytes, const void *key, std::size_t keyBytes, int keyNumber,
                            int operation, int lock) override;
            std::uint32_t dfaAbs() override;
            bool dfaAcqAbsLock(void *record, std::size_t recordBytes, std::uint32_t position, int keyNumber,
                               int lock) override;
            void dfaGetAbsLock(void *record, std::uint32_t position, int keyNumber, int lock) override;
            bool dfaUpdateDup(const void *record, std::size_t recordBytes) override;
            bool dfaInsertDup(const void *record, std::size_t recordBytes) override;
            bool dfaInsertVariable(const void *record, std::size_t recordBytes) override;
            void dfaDelete() override;
            void internal_error(std::string_view message, int user) override;
            void shocst(std::string_view title, std::string_view message) override;

        private:
            bool playerSelected() const
            {
                return selected_ == RecordTable::player;
            }

            std::size_t positionFor(std::string_view account) const;
            void selectPlayer(std::size_t slot, bool writable = true);
            void requirePlayerStore() const;
            bool characterNameUsedByOther(const PlayerRecord &player) const;
            void savePlayer(const PlayerRecord &player);

            std::function<void(std::string_view, int)> errorHandler_;
            WorldRuntime &world_;
            PlayerCommandHost &host_;
            RecordTable selected_ = RecordTable::bankbook;
            std::vector<RecordTable> selectionStack_;
            // These are opaque, one-based host positions in initial account order.
            // Tombstones preserve positions during this adapter's lifetime. The
            // original Btrieve page/slot number and key-1 duplicate order remain open.
            std::vector<std::string> accounts_;
            std::size_t playerSlot_ = 0;
            bool playerPositionValid_ = false;
            bool playerWritable_ = false;
            int playerKeyNumber_ = 0;
            PlayerRecord playerScratch_{};
    };

} // namespace wccmmud::runtime
