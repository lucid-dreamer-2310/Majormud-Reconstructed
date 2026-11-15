#include "player_store.hpp"
#include "state_archive.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace wccmmud::runtime
{
    namespace
    {
        constexpr char magic[8] = {'M', 'M', 'S', 'T', 'A', 'T', 'E', '1'};

        std::string accountKey(std::string_view account)
        {
            std::string result;
            constexpr char hex[] = "0123456789abcdef";
            for (unsigned char ch : account)
            {
                ch = static_cast<unsigned char>(std::tolower(ch));
                result.push_back(hex[ch >> 4]);
                result.push_back(hex[ch & 15]);
            }
            if (result.empty())
            {
                throw std::runtime_error("Empty player account key");
            }
            return result;
        }

        std::string genericKey(const GenericRecordKey &key)
        {
            // WGSGEN2 key0 is account[30] + service[25]. The 56-byte record
            // prefix includes alignment at byte55; it must not distinguish keys.
            // This remains the host's bounded byte-key model: ZSTRING termination,
            // GALCAPS collation and physical duplicate ordering are separate gaps.
            return std::string(reinterpret_cast<const char *>(&key), 55);
        }

        void writeFile(const std::filesystem::path &target, const void *data, std::size_t size)
        {
            auto temporary = target;
            temporary += ".tmp";
            {
                std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
                file.exceptions(std::ios::badbit | std::ios::failbit);
                file.write(static_cast<const char *>(data), static_cast<std::streamsize>(size));
                file.close();
            }
#ifdef _WIN32
            if (!MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            {
                throw std::runtime_error("Could not replace player state file");
            }
#else
            std::filesystem::rename(temporary, target);
#endif
        }

        void validatePlayer(const PlayerRecord &player)
        {
            if (!std::memchr(player.bbsName, '\0', sizeof player.bbsName) ||
                !std::memchr(player.characterName.first, '\0', sizeof player.characterName.first) ||
                !std::memchr(player.characterName.last, '\0', sizeof player.characterName.last))
            {
                throw std::runtime_error("Invalid player checkpoint name fields");
            }
        }
    } // namespace

    PlayerStore::PlayerStore(std::filesystem::path directory) : directory_(std::move(directory))
    {
        std::filesystem::create_directories(directory_);
        const auto path = directory_ / "runtime.state";
        if (!std::filesystem::exists(path))
        {
            return;
        }
        if (std::filesystem::file_size(path) > 256u * 1024u * 1024u)
        {
            throw std::runtime_error("Oversized local runtime checkpoint");
        }
        std::ifstream file(path, std::ios::binary);
        file.exceptions(std::ios::badbit);
        if (!file)
        {
            throw std::runtime_error("Could not open local runtime checkpoint");
        }
        const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file), {}};
        StateReader input(bytes);
        char signature[8]{};
        input.raw(signature, sizeof signature);
        if (std::memcmp(signature, magic, sizeof magic) != 0 || input.value<std::uint32_t>() != sizeof(PlayerRecord))
        {
            throw std::runtime_error("Unsupported local runtime checkpoint");
        }
        const auto playerCount = input.count(100000);
        for (std::uint32_t i = 0; i < playerCount; ++i)
        {
            StoredRuntimePlayer stored;
            stored.player = input.value<PlayerRecord>();
            stored.customStatline = input.text(255);
            validatePlayer(stored.player);
            const auto key = accountKey(stored.player.bbsName);
            if (!players_.emplace(key, std::move(stored)).second)
            {
                throw std::runtime_error("Duplicate player checkpoint key");
            }
        }
        const auto genericCount = input.count(1000000);
        for (std::uint32_t i = 0; i < genericCount; ++i)
        {
            const auto record = input.block(65536);
            insert(record.data(), record.size());
        }
        world_ = input.block(256u * 1024u * 1024u);
        input.finish();
    }

    std::vector<StoredRuntimePlayer> PlayerStore::players() const
    {
        std::vector<StoredRuntimePlayer> result;
        for (const auto &[key, player] : players_)
        {
            result.push_back(player);
        }
        return result;
    }

    const PlayerRecord *PlayerStore::find(std::string_view account) const
    {
        const auto found = players_.find(accountKey(account));
        return found == players_.end() ? nullptr : &found->second.player;
    }

    const PlayerRecord *PlayerStore::findByCharacterName(std::string_view name, int operation) const
    {
        if (operation != 5 && operation != 9 && operation != 11)
        {
            throw std::invalid_argument("Unsupported player name-key operation");
        }
        if (name.size() >= sizeof(PlayerRecord{}.name))
        {
            throw std::invalid_argument("Player character-name key exceeds its native field");
        }
        const std::string sought(name);
        const PlayerRecord *selected = nullptr;
        for (const auto &[account, stored] : players_)
        {
            (void)account;
            const auto *candidate = &stored.player;
            const auto comparison = std::strcmp(candidate->name, sought.c_str());
            if (operation == 5)
            {
                if (comparison == 0)
                {
                    return candidate;
                }
            }
            else if (operation == 9 && comparison >= 0 &&
                     (!selected || std::strcmp(candidate->name, selected->name) < 0))
            {
                selected = candidate;
            }
            else if (operation == 11 && comparison <= 0 &&
                     (!selected || std::strcmp(candidate->name, selected->name) > 0))
            {
                selected = candidate;
            }
        }
        return selected;
    }

    std::optional<std::uint32_t> PlayerStore::playerPosition(std::string_view account) const
    {
        const auto found = players_.find(accountKey(account));
        if (found == players_.end())
        {
            return std::nullopt;
        }
        return static_cast<std::uint32_t>(std::distance(players_.begin(), found) + 1);
    }

    bool PlayerStore::firstByReportKey(PlayerRecord &player, std::uint32_t &absolutePosition) const
    {
        const StoredRuntimePlayer *selected = nullptr;
        std::uint32_t selectedPosition = 0;
        std::uint32_t position = 0;
        for (const auto &[account, stored] : players_)
        {
            (void)account;
            ++position;
            if (!selected || stored.player.legacyExperience > selected->player.legacyExperience)
            {
                selected = &stored;
                selectedPosition = position;
            }
        }
        if (!selected)
        {
            return false;
        }
        player = selected->player;
        absolutePosition = selectedPosition;
        return true;
    }

    bool PlayerStore::nextAfterAbsolute(std::uint32_t previousAbsolute, PlayerRecord &player,
                                        std::uint32_t &absolutePosition) const
    {
        if (previousAbsolute == 0 || previousAbsolute > players_.size())
        {
            return false;
        }
        auto previous = players_.begin();
        std::advance(previous, static_cast<std::ptrdiff_t>(previousAbsolute - 1));
        const auto previousKey = previous->second.player.legacyExperience;

        const StoredRuntimePlayer *selected = nullptr;
        std::uint32_t selectedPosition = 0;
        std::uint32_t position = 0;
        for (const auto &[account, stored] : players_)
        {
            (void)account;
            ++position;
            const bool follows = stored.player.legacyExperience < previousKey ||
                                 (stored.player.legacyExperience == previousKey && position > previousAbsolute);
            if (!follows)
            {
                continue;
            }
            if (!selected || stored.player.legacyExperience > selected->player.legacyExperience ||
                (stored.player.legacyExperience == selected->player.legacyExperience && position < selectedPosition))
            {
                selected = &stored;
                selectedPosition = position;
            }
        }
        if (!selected)
        {
            return false;
        }
        player = selected->player;
        absolutePosition = selectedPosition;
        return true;
    }

    bool PlayerStore::replaceNative(const PlayerRecord &player)
    {
        validatePlayer(player);
        const auto key = accountKey(player.bbsName);
        const auto found = players_.find(key);
        if (found == players_.end())
        {
            return false;
        }
        for (const auto &[otherKey, stored] : players_)
        {
            if (otherKey != key && std::strcmp(stored.player.name, player.name) == 0)
            {
                return false;
            }
        }
        found->second.player = player; // Keep the host-only custom statline.
        return true;
    }

    bool PlayerStore::insertNative(const PlayerRecord &player)
    {
        validatePlayer(player);
        const auto key = accountKey(player.bbsName);
        if (players_.find(key) != players_.end() || findByCharacterName(player.name, 5))
        {
            return false;
        }
        players_.emplace(key, StoredRuntimePlayer{player, {}});
        return true;
    }

    void PlayerStore::save(const PlayerRecord &player, std::string_view custom)
    {
        if (custom.size() > 255)
        {
            throw std::runtime_error("Oversized local custom statline");
        }
        validatePlayer(player);
        players_[accountKey(player.bbsName)] = {player, std::string(custom)};
    }

    void PlayerStore::erase(std::string_view account)
    {
        players_.erase(accountKey(account));
    }

    void PlayerStore::checkpoint(std::vector<unsigned char> world)
    {
        StateWriter output;
        output.raw(magic, sizeof magic);
        output.value(static_cast<std::uint32_t>(sizeof(PlayerRecord)));
        output.count(players_.size());
        for (const auto &[key, stored] : players_)
        {
            output.value(stored.player);
            output.text(stored.customStatline);
        }
        output.count(generic_.size());
        for (const auto &[key, record] : generic_)
        {
            output.block(record);
        }
        output.block(world);
        if (output.bytes.size() > 256u * 1024u * 1024u)
        {
            throw std::runtime_error("Oversized local runtime checkpoint");
        }
        writeFile(directory_ / "runtime.state", output.bytes.data(), output.bytes.size());
        world_ = std::move(world);
    }

    bool PlayerStore::loadByKey(const GenericRecordKey &key, void *destination, std::size_t size)
    {
        const auto found = generic_.find(genericKey(key));
        if (found == generic_.end())
        {
            return false;
        }
        std::memset(destination, 0, size);
        std::memcpy(destination, found->second.data(), std::min(size, found->second.size()));
        selected_ = found->first;
        return true;
    }

    void PlayerStore::deleteLoaded()
    {
        if (selected_.empty())
        {
            return;
        }
        positions_.at(handles_.at(selected_)).clear();
        handles_.erase(selected_);
        generic_.erase(selected_);
        selected_.clear();
    }

    void PlayerStore::insert(const void *source, std::size_t size)
    {
        if (size < sizeof(GenericRecordKey) || size > 65536)
        {
            throw std::runtime_error("Invalid generic record size");
        }
        GenericRecordKey key{};
        std::memcpy(&key, source, sizeof key);
        const auto encoded = genericKey(key);
        if (handles_.find(encoded) == handles_.end())
        {
            if (positions_.size() >= 0xffffffffu)
            {
                throw std::runtime_error("Too many generic record handles");
            }
            handles_[encoded] = static_cast<std::uint32_t>(positions_.size());
            positions_.push_back(encoded);
        }
        const auto *first = static_cast<const unsigned char *>(source);
        generic_[encoded] = {first, first + size};
    }

    bool PlayerStore::firstAbsolutePosition(std::uint32_t &position)
    {
        position = 0;
        while (position < positions_.size() && positions_[position].empty())
        {
            ++position;
        }
        return position < positions_.size();
    }

    bool PlayerStore::loadAbsolutePosition(std::uint32_t position, GenericScanRecord &record)
    {
        if (!acquireAbsolute(position))
        {
            return false;
        }
        record = genericData_.prefix;
        return true;
    }

    bool PlayerStore::nextAbsolutePosition(std::uint32_t &position)
    {
        if (position >= positions_.size())
        {
            return false;
        }
        do
        {
            ++position;
        } while (position < positions_.size() && positions_[position].empty());
        return position < positions_.size();
    }

    bool PlayerStore::loadGenericPosition(std::uint32_t position)
    {
        if (position >= positions_.size() || positions_[position].empty())
        {
            return false;
        }
        const auto &row = generic_.at(positions_[position]);
        // The file format also permits larger blobs for other adapters. Their
        // native oversized-Btrieve result is not implemented by this bounded bank.
        if (row.size() > sizeof genericData_)
        {
            throw std::runtime_error("Generic cleanup record exceeds native 8192-byte bank");
        }
        std::memcpy(&genericData_, row.data(), row.size()); // Retain unloaded tail.
        selected_ = positions_[position];
        return true;
    }

    bool PlayerStore::stepLock(std::uint16_t operation)
    {
        std::uint32_t position = 0;
        if (operation == 33)
        {
            if (!firstAbsolutePosition(position))
            {
                return false;
            }
        }
        else if (operation == 24)
        {
            position = absolutePosition();
            if (!nextAbsolutePosition(position))
            {
                return false;
            }
        }
        else
        {
            throw std::invalid_argument("Unsupported generic cleanup step operation");
        }
        return loadGenericPosition(position);
    }

    std::uint32_t PlayerStore::absolutePosition()
    {
        if (selected_.empty())
        {
            throw std::runtime_error("Generic absolute position without a selected record");
        }
        return handles_.at(selected_);
    }

    bool PlayerStore::acquireAbsolute(std::uint32_t position)
    {
        // WGS0044f818..44f81e writes the position before the Btrieve operation,
        // including its failure path. The reconstructed host stores little endian.
        auto *prefix = reinterpret_cast<unsigned char *>(&genericData_);
        for (unsigned i = 0; i < 4; ++i)
        {
            prefix[i] = static_cast<unsigned char>(position >> (i * 8));
        }
        return loadGenericPosition(position);
    }

    void PlayerStore::getAbsolute(std::uint32_t position)
    {
        // Native Get uses the acquire operation and fatal-policy failure. A modern
        // host exception exposes that failure rather than continuing to delete.
        if (!acquireAbsolute(position))
        {
            throw std::runtime_error("Generic absolute get failed");
        }
    }
} // namespace wccmmud::runtime
