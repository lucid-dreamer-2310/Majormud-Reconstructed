#include "stored_player_table.hpp"

#include "native_dependency.hpp"
#include "player_command_runtime.hpp"
#include "player_store.hpp"
#include "world_runtime.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace wccmmud::runtime
{
    namespace
    {

        std::string_view field(const char *data, std::size_t size)
        {
            const auto *end = static_cast<const char *>(std::memchr(data, '\0', size));
            return {data, static_cast<std::size_t>((end ? end : data + size) - data)};
        }

        std::string accountKey(std::string_view account)
        {
            std::string key(account);
            for (char &ch : key)
            {
                ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            }
            return key;
        }

        std::string_view accountName(const PlayerRecord &player)
        {
            return field(player.bbsName, sizeof player.bbsName);
        }

        std::string_view characterName(const PlayerRecord &player)
        {
            return field(player.name, sizeof player.name);
        }

        void requireRecord(const void *record, std::size_t bytes)
        {
            if (!record || bytes != sizeof(PlayerRecord))
            {
                throw NativeDependencyError("Stored-player operation requires one full native player record");
            }
        }

    } // namespace

    StoredPlayerTable::StoredPlayerTable(WorldRuntime &world, PlayerCommandHost &host,
                                         std::function<void(std::string_view, int)> errorHandler)
        : errorHandler_(std::move(errorHandler)), world_(world), host_(host)
    {
        if (!host_.store)
        {
            return;
        }
        // PlayerStore is keyed by case-folded account. Its enumeration provides a
        // deterministic local position policy, not the original Btrieve page order.
        for (const auto &stored : host_.store->players())
        {
            accounts_.emplace_back(accountName(stored.player));
        }
    }

    void StoredPlayerTable::requirePlayerStore() const
    {
        if (!host_.store)
        {
            throw NativeDependencyError("Native player table requires shared stored-player persistence");
        }
    }

    std::size_t StoredPlayerTable::positionFor(std::string_view account) const
    {
        const auto key = accountKey(account);
        for (std::size_t slot = 0; slot < accounts_.size(); ++slot)
        {
            if (!accounts_[slot].empty() && accountKey(accounts_[slot]) == key)
            {
                return slot;
            }
        }
        return accounts_.size();
    }

    void StoredPlayerTable::selectPlayer(std::size_t slot, bool writable)
    {
        playerSlot_ = slot;
        playerPositionValid_ = true;
        playerWritable_ = writable;
    }

    void StoredPlayerTable::dfaSetBlk(RecordTable table)
    {
        world_.dfaSetBlk(table);
        selectionStack_.push_back(selected_);
        selected_ = table;
    }

    void StoredPlayerTable::dfaRstBlk()
    {
        if (selectionStack_.empty())
        {
            throw std::logic_error("Unbalanced stored-player selected-block stack");
        }
        world_.dfaRstBlk();
        selected_ = selectionStack_.back();
        selectionStack_.pop_back();
    }

    bool StoredPlayerTable::dfaQuery(const void *key, std::size_t keyBytes, int keyNumber, int operation)
    {
        if (!playerSelected())
        {
            return world_.dfaQuery(key, keyBytes, keyNumber, operation);
        }
        requirePlayerStore();
        playerKeyNumber_ = keyNumber;
        if (!key || (keyNumber != 0 && keyNumber != 1) || operation != 0x37 || keyBytes != 30)
        {
            throw NativeDependencyError("Unsupported stored-player key query");
        }
        if (keyNumber == 1)
        {
            // The stock WGS name index is case-sensitive: MudMage matches the
            // roster character key while mudmage and its display title do not.
            const auto *player = host_.store->findByCharacterName(std::string_view(static_cast<const char *>(key)), 5);
            if (!player)
            {
                return false;
            }
            const auto slot = positionFor(accountName(*player));
            if (slot == accounts_.size())
            {
                return false;
            }
            selectPlayer(slot, false);
            return true;
        }
        const auto account = field(static_cast<const char *>(key), keyBytes);
        const auto slot = positionFor(account);
        if (slot == accounts_.size() || !host_.store->find(accounts_[slot]))
        {
            return false;
        }
        // Query Equal positions a key. The following Get Absolute in the native
        // save pattern acquires the writable full-record cursor.
        selectPlayer(slot, false);
        return true;
    }

    bool StoredPlayerTable::dfaQueryNextPosition(int operation)
    {
        if (!playerSelected())
        {
            return world_.dfaQueryNextPosition(operation);
        }
        throw NativeDependencyError("Stored-player query-next requires original key traversal evidence");
    }

    bool StoredPlayerTable::dfaStepLock(void *record, std::size_t bytes, int operation, int lock)
    {
        if (!playerSelected())
        {
            return world_.dfaStepLock(record, bytes, operation, lock);
        }
        throw NativeDependencyError("Stored-player physical step requires original Btrieve order");
    }

    bool StoredPlayerTable::dfaAcqLock(void *record, std::size_t recordBytes, const void *key, std::size_t keyBytes,
                                       int keyNumber, int operation, int lock)
    {
        if (!playerSelected())
        {
            return world_.dfaAcqLock(record, recordBytes, key, keyBytes, keyNumber, operation, lock);
        }
        requirePlayerStore();
        playerKeyNumber_ = keyNumber;
        if (!key || keyNumber != 1 ||
            (operation != 5 && operation != 8 && operation != 9 && operation != 10 && operation != 11) || lock != 0 ||
            (record && recordBytes != sizeof(PlayerRecord)))
        {
            throw NativeDependencyError("Unsupported stored-player character-name acquire");
        }

        const auto sought = field(static_cast<const char *>(key), keyBytes);

        struct Match
        {
                std::string name;
                std::string account;
                std::size_t slot;
        };

        std::vector<Match> ordered;
        ordered.reserve(accounts_.size());
        for (std::size_t slot = 0; slot < accounts_.size(); ++slot)
        {
            if (accounts_[slot].empty())
            {
                continue;
            }
            const auto *player = host_.store->find(accounts_[slot]);
            if (!player)
            {
                continue;
            }
            ordered.push_back({std::string(characterName(*player)), accounts_[slot], slot});
        }
        // The original DAT header defines a unique 30-byte Zstring key at +0x1e
        // without a numbered ACS. Its precise WBTRV32 edge collation remains
        // uncaptured; sameas validation remains in the native caller.
        std::sort(ordered.begin(), ordered.end(),
                  [](const Match &a, const Match &b)
                  { return a.name != b.name ? a.name < b.name : accountKey(a.account) < accountKey(b.account); });
        const Match *chosen = nullptr;
        for (const auto &candidate : ordered)
        {
            const int comparison = candidate.name.compare(sought);
            if (operation == 5 && comparison == 0)
            {
                chosen = &candidate;
                break;
            }
            if (operation == 8 && comparison > 0)
            {
                chosen = &candidate;
                break;
            }
            if (operation == 9 && comparison >= 0)
            {
                chosen = &candidate;
                break;
            }
            if (operation == 10 && comparison < 0)
            {
                chosen = &candidate;
            }
            if (operation == 11 && comparison <= 0)
            {
                chosen = &candidate;
            }
        }
        if (!chosen)
        {
            return false;
        }
        const auto *player = host_.store->find(chosen->account);
        if (!player)
        {
            return false;
        }
        playerScratch_ = *player;
        if (record)
        {
            std::memcpy(record, player, sizeof(PlayerRecord));
        }
        selectPlayer(chosen->slot);
        return true;
    }

    std::uint32_t StoredPlayerTable::dfaAbs()
    {
        if (!playerSelected())
        {
            return world_.dfaAbs();
        }
        if (!playerPositionValid_)
        {
            throw NativeDependencyError("Stored-player absolute position is not established");
        }
        return static_cast<std::uint32_t>(playerSlot_ + 1);
    }

    bool StoredPlayerTable::dfaAcqAbsLock(void *record, std::size_t bytes, std::uint32_t position, int keyNumber,
                                          int lock)
    {
        if (!playerSelected())
        {
            return world_.dfaAcqAbsLock(record, bytes, position, keyNumber, lock);
        }
        requirePlayerStore();
        playerKeyNumber_ = keyNumber;
        if (keyNumber != 0 || lock != 0 || (record && bytes != sizeof(PlayerRecord)))
        {
            throw NativeDependencyError("Unsupported stored-player absolute acquire");
        }
        if (!position || position > accounts_.size())
        {
            return false;
        }
        const auto slot = static_cast<std::size_t>(position - 1);
        if (accounts_[slot].empty())
        {
            return false;
        }
        const auto *player = host_.store->find(accounts_[slot]);
        if (!player)
        {
            return false;
        }
        playerScratch_ = *player;
        if (record)
        {
            std::memcpy(record, player, sizeof(PlayerRecord));
        }
        selectPlayer(slot);
        return true;
    }

    void StoredPlayerTable::dfaGetAbsLock(void *record, std::uint32_t position, int keyNumber, int lock)
    {
        if (!playerSelected())
        {
            world_.dfaGetAbsLock(record, position, keyNumber, lock);
            return;
        }
        if (!dfaAcqAbsLock(record, record ? sizeof(PlayerRecord) : 0, position, keyNumber, lock))
        {
            throw NativeDependencyError("GET-ABSOLUTE: missing stored-player record");
        }
    }

    void StoredPlayerTable::savePlayer(const PlayerRecord &player)
    {
        requirePlayerStore();
        const auto account = accountName(player);
        std::string customStatline;
        for (const auto &stored : host_.store->players())
        {
            if (accountKey(accountName(stored.player)) == accountKey(account))
            {
                customStatline = stored.customStatline;
                break;
            }
        }
        host_.store->save(player, customStatline);
        if (host_.mirrorStoredPlayer)
        {
            host_.mirrorStoredPlayer(player);
        }
    }

    bool StoredPlayerTable::characterNameUsedByOther(const PlayerRecord &player) const
    {
        requirePlayerStore();
        for (const auto &stored : host_.store->players())
        {
            if (accountKey(accountName(stored.player)) != accountKey(accountName(player)) &&
                characterName(stored.player) == characterName(player))
            {
                return true;
            }
        }
        return false;
    }

    bool StoredPlayerTable::dfaUpdateDup(const void *record, std::size_t bytes)
    {
        if (!playerSelected())
        {
            return world_.dfaUpdateDup(record, bytes);
        }
        requireRecord(record, bytes);
        if (!playerPositionValid_ || !playerWritable_ || playerSlot_ >= accounts_.size() ||
            accounts_[playerSlot_].empty())
        {
            throw NativeDependencyError("Stored-player update has no acquired record");
        }
        const auto &player = *static_cast<const PlayerRecord *>(record);
        if (accountName(player) != std::string_view(accounts_[playerSlot_]))
        {
            throw NativeDependencyError("Stored-player account key cannot change during update");
        }
        if (!host_.store->find(accounts_[playerSlot_]))
        {
            return false;
        }
        if (characterNameUsedByOther(player))
        {
            return false;
        }
        savePlayer(player);
        playerScratch_ = player;
        return true;
    }

    bool StoredPlayerTable::dfaInsertDup(const void *record, std::size_t bytes)
    {
        if (!playerSelected())
        {
            return world_.dfaInsertDup(record, bytes);
        }
        requireRecord(record, bytes);
        requirePlayerStore();
        const auto &player = *static_cast<const PlayerRecord *>(record);
        const auto account = accountName(player);
        if (account.empty() || host_.store->find(account) || characterNameUsedByOther(player))
        {
            return false;
        }
        savePlayer(player);
        accounts_.emplace_back(account);
        playerScratch_ = player;
        selectPlayer(accounts_.size() - 1);
        // WG dfaInsertDup passes key 0 to the engine without replacing lastkn.
        return true;
    }

    bool StoredPlayerTable::dfaInsertVariable(const void *record, std::size_t bytes)
    {
        if (!playerSelected())
        {
            return world_.dfaInsertVariable(record, bytes);
        }
        throw NativeDependencyError("Stored-player variable-length insert is not a native player-table path");
    }

    void StoredPlayerTable::dfaDelete()
    {
        if (!playerSelected())
        {
            world_.dfaDelete();
            return;
        }
        requirePlayerStore();
        if (!playerPositionValid_ || !playerWritable_ || playerSlot_ >= accounts_.size() ||
            accounts_[playerSlot_].empty())
        {
            throw NativeDependencyError("Stored-player delete has no selected record");
        }
        host_.store->erase(accounts_[playerSlot_]);
        accounts_[playerSlot_].clear();
        playerPositionValid_ = playerWritable_ = false;
    }

    void StoredPlayerTable::internal_error(std::string_view message, int user)
    {
        if (errorHandler_)
        {
            errorHandler_(message, user);
        }
        else
        {
            world_.internal_error(message, user);
        }
    }

    void StoredPlayerTable::shocst(std::string_view title, std::string_view message)
    {
        world_.shocst(title, message);
    }

} // namespace wccmmud::runtime
