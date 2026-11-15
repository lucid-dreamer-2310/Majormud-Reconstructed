#pragma once

#include "game_records.hpp"
#include "persistent_info.hpp"
#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace wccmmud::runtime
{
    struct StoredRuntimePlayer
    {
            PlayerRecord player{};
            std::string customStatline;
    };

    // Versioned local-host storage. These files are not the WGServer player DAT
    // format, and are kept separate from the immutable converted game content.
    class PlayerStore final : public GenericRecordStore, public GenericCleanupStore
    {
        public:
            explicit PlayerStore(std::filesystem::path directory);
            std::vector<StoredRuntimePlayer> players() const;
            const PlayerRecord *find(std::string_view account) const;
            // wccuser2 key 1 is a unique 30-byte ZSTRING at PlayerRecord +0x1e.
            // Operations 5/9/11 are equal, greater-or-equal and less-or-equal.
            const PlayerRecord *findByCharacterName(std::string_view name, int operation) const;
            // Host-local absolute positions are scoped to an uninterrupted lookup and
            // update. They are not claimed to be original Btrieve physical positions.
            std::optional<std::uint32_t> playerPosition(std::string_view account) const;
            // Bounded WCCUSER2 key-2 traversal for the native gang-member report.
            // Rows use descending unsigned legacy-experience order; duplicate-key ties
            // use the host-local account-map ordinal because original Btrieve tie
            // history is not available in local checkpoints.
            bool firstByReportKey(PlayerRecord &player, std::uint32_t &absolutePosition) const;
            bool nextAfterAbsolute(std::uint32_t previousAbsolute, PlayerRecord &player,
                                   std::uint32_t &absolutePosition) const;
            bool replaceNative(const PlayerRecord &player);
            bool insertNative(const PlayerRecord &player);
            void save(const PlayerRecord &player, std::string_view customStatline);
            void erase(std::string_view account);
            // Save the complete player/world generation with one atomic file replace.
            // Native save callbacks stage records; the host commits after the command.
            void checkpoint(std::vector<unsigned char> world);

            const std::vector<unsigned char> &worldState() const
            {
                return world_;
            }

            bool loadByKey(const GenericRecordKey &, void *, std::size_t) override;
            void deleteLoaded() override;
            void insert(const void *, std::size_t) override;
            bool firstAbsolutePosition(std::uint32_t &) override;
            bool loadAbsolutePosition(std::uint32_t, GenericScanRecord &) override;
            bool nextAbsolutePosition(std::uint32_t &) override;

            // This host has one bound generic namespace; no WG block stack is needed.
            void selectGenericBlock() override
            {
            }

            void restoreBlock() override
            {
            }

            bool stepLock(std::uint16_t operation) override;
            std::uint32_t absolutePosition() override;
            bool acquireAbsolute(std::uint32_t position) override;
            void getAbsolute(std::uint32_t position) override;

            GenericScanRecord &recordBuffer() override
            {
                return genericData_.prefix;
            }

        private:
            bool loadGenericPosition(std::uint32_t position);
            std::filesystem::path directory_;
            std::map<std::string, StoredRuntimePlayer> players_;
            std::map<std::string, std::vector<unsigned char>> generic_;
            std::map<std::string, std::uint32_t> handles_;
            // Native previousAbsolute=0 means no previous row. Reserve handle0.
            std::vector<std::string> positions_{std::string{}};
            std::vector<unsigned char> world_;
            std::string selected_;

            struct GenericData
            {
                    GenericScanRecord prefix{};
                    std::array<unsigned char, 8192 - sizeof(GenericScanRecord)> tail{};
            } genericData_;

            static_assert(sizeof(GenericData) == 8192);
    };
} // namespace wccmmud::runtime
