#include "room_table.hpp"
#include "ordered_record_key.hpp"
#include "cold_start_monster_state.hpp"
#include <cstring>
#include <limits>
#include <stdexcept>

namespace wccmmud::runtime
{
    namespace
    {
        RoomRecord fullRecord(const void *bytes, std::size_t size)
        {
            if (!bytes || size != sizeof(RoomRecord))
            {
                throw std::runtime_error("Room record size mismatch");
            }
            RoomRecord record;
            std::memcpy(&record, bytes, size);
            return record;
        }
    } // namespace

    RoomTable::RoomTable(const DatStore &source) : source_(source)
    {
        reset();
    }

    void RoomTable::reset()
    {
        physical_ = source_.roomKeysInRecordOrder();
        sourceCount_ = physical_.size();
        index_.clear();
        changed_.clear();
        position_.reset();
        logical_.reset();
        writable_ = false;
        for (std::size_t i = 0; i < physical_.size(); ++i)
        {
            if (!index_.emplace(physical_[i], static_cast<std::uint32_t>(i)).second)
            {
                throw std::runtime_error("Duplicate source room key");
            }
        }
    }

    bool RoomTable::live(std::uint32_t position) const
    {
        if (position >= physical_.size())
        {
            return false;
        }
        const auto found = index_.find(physical_[position]);
        return found != index_.end() && found->second == position;
    }

    bool RoomTable::copy(void *bytes, std::size_t size, std::uint32_t position) const
    {
        if (!live(position))
        {
            return false;
        }
        if (size > sizeof(RoomRecord))
        {
            throw std::runtime_error("Room record size mismatch");
        }
        if (!bytes)
        {
            return true;
        }
        const auto k = physical_[position];
        const auto found = changed_.find(k);
        if (found != changed_.end())
        {
            std::memcpy(bytes, &found->second, size);
        }
        else
        {
            RoomRecord record;
            if (!source_.copyRoomRecord(static_cast<std::uint32_t>(k), static_cast<std::uint32_t>(k >> 32), record))
            {
                throw std::runtime_error("Missing immutable room record");
            }
            // Only untouched imported records lose the previous game's instances.
            // A saved local room overlay is read verbatim on every later refill.
            clearUnrestoredRoomMonsterState(record);
            std::memcpy(bytes, &record, size);
        }
        return true;
    }

    bool RoomTable::absolute(void *bytes, std::size_t size, std::uint32_t position)
    {
        if (!copy(bytes, size, position))
        {
            return false;
        }
        position_ = position;
        logical_ = physical_[position];
        writable_ = true;
        return true;
    }

    bool RoomTable::acquire(void *bytes, std::size_t size, const void *rawKey, std::size_t keySize, int operation)
    {
        const bool keyOnly = operation >= 55 && operation <= 63;
        if (keyOnly)
        {
            operation -= 50;
        }
        if (operation < 5 || operation > 13)
        {
            throw std::runtime_error("Unsupported room key operation");
        }
        auto found = index_.end();
        if (operation == 12)
        {
            found = index_.begin();
        }
        else if (operation == 13)
        {
            if (!index_.empty())
            {
                found = std::prev(index_.end());
            }
        }
        else
        {
            Key sought = 0;
            if (operation == 6 || operation == 7 || !rawKey)
            {
                if (!logical_)
                {
                    throw std::runtime_error("Room logical position is not established");
                }
                sought = *logical_;
            }
            else
            {
                if (keySize != sizeof(Key))
                {
                    throw std::runtime_error("Room lookup key must contain map and room");
                }
                // Native keys are little-endian DWORD map followed by DWORD room.
                std::uint32_t parts[2];
                std::memcpy(parts, rawKey, sizeof parts);
                sought = key(parts[0], parts[1]);
            }
            found = select_record_key(index_, operation, sought);
        }
        if (found == index_.end())
        {
            return false;
        }
        if (!absolute(keyOnly ? nullptr : bytes, keyOnly ? 0 : size, found->second))
        {
            return false;
        }
        writable_ = !keyOnly;
        return true;
    }

    bool RoomTable::step(void *bytes, std::size_t size, int operation)
    {
        if (operation != 24 && operation != 33 && operation != 34 && operation != 35)
        {
            throw std::runtime_error("Unsupported room physical step operation");
        }
        if ((operation == 24 || operation == 35) && !position_)
        {
            throw std::runtime_error("Room physical position is not established");
        }
        const bool reverse = operation == 34 || operation == 35;
        const std::int64_t start = operation == 24   ? std::int64_t(*position_) + 1
                                   : operation == 35 ? std::int64_t(*position_) - 1
                                   : reverse         ? std::int64_t(physical_.size()) - 1
                                                     : 0;
        std::optional<std::uint32_t> selected;
        for (auto i = start; i >= 0 && i < std::int64_t(physical_.size()); i += reverse ? -1 : 1)
        {
            if (!live(static_cast<std::uint32_t>(i)))
            {
                continue;
            }
            selected = static_cast<std::uint32_t>(i);
            break;
        }
        if (!selected || !copy(bytes, size, *selected))
        {
            return false;
        }
        position_ = selected;
        writable_ = true; // STEP leaves the logical key path alone.
        return true;
    }

    std::uint32_t RoomTable::position() const
    {
        if (!position_ || !live(*position_))
        {
            throw std::runtime_error("Room absolute position is not established");
        }
        return *position_;
    }

    bool RoomTable::update(const void *bytes, std::size_t size)
    {
        if (!position_ || !live(*position_))
        {
            return false;
        }
        if (!writable_)
        {
            throw std::runtime_error("Room update requires an acquired record");
        }
        const auto record = fullRecord(bytes, size);
        const auto k = key(record.mapNumber, record.roomNumber);
        if (k != physical_[*position_])
        {
            throw std::runtime_error("Room primary key is not modifiable");
        }
        changed_[k] = record;
        return true;
    }

    bool RoomTable::insert(const void *bytes, std::size_t size)
    {
        const auto record = fullRecord(bytes, size);
        const auto k = key(record.mapNumber, record.roomNumber);
        if (index_.count(k))
        {
            return false;
        }
        if (physical_.size() >= std::numeric_limits<std::uint32_t>::max())
        {
            throw std::runtime_error("Room physical handles exhausted");
        }
        const auto position = static_cast<std::uint32_t>(physical_.size());
        physical_.push_back(k);
        index_.emplace(k, position);
        changed_[k] = record;
        position_ = position;
        logical_ = k;
        writable_ = true;
        return true;
    }

    void RoomTable::erase()
    {
        const auto pos = position();
        if (!writable_)
        {
            throw std::runtime_error("Room delete requires an acquired record");
        }
        const auto k = physical_[pos];
        index_.erase(k);
        changed_.erase(k);
        writable_ = false;
        // Retain physical and logical anchors; other absolute handles stay valid.
    }

    std::vector<RoomTable::Key> RoomTable::appendedKeys() const
    {
        return {physical_.begin() + sourceCount_, physical_.end()};
    }

    std::vector<std::uint32_t> RoomTable::deletedPositions() const
    {
        std::vector<std::uint32_t> result;
        for (std::uint32_t i = 0; i < physical_.size(); ++i)
        {
            if (!live(i))
            {
                result.push_back(i);
            }
        }
        return result;
    }

    void RoomTable::restore(const std::vector<RoomRecord> &records, const std::vector<Key> &appended,
                            const std::vector<std::uint32_t> &deleted)
    {
        reset();
        physical_.insert(physical_.end(), appended.begin(), appended.end());
        const std::set<std::uint32_t> removed(deleted.begin(), deleted.end());
        if (removed.size() != deleted.size() || (!removed.empty() && *removed.rbegin() >= physical_.size()))
        {
            throw std::runtime_error("Invalid checkpoint room tombstone");
        }
        index_.clear();
        for (std::uint32_t i = 0; i < physical_.size(); ++i)
        {
            if (!removed.count(i) && !index_.emplace(physical_[i], i).second)
            {
                throw std::runtime_error("Duplicate checkpoint room key");
            }
        }
        for (const auto &record : records)
        {
            const auto k = key(record.mapNumber, record.roomNumber);
            if (!index_.count(k) || !changed_.emplace(k, record).second)
            {
                throw std::runtime_error("Checkpoint room is missing or duplicated in this content set");
            }
        }
        for (std::size_t i = sourceCount_; i < physical_.size(); ++i)
        {
            if (live(static_cast<std::uint32_t>(i)) && !changed_.count(physical_[i]))
            {
                throw std::runtime_error("Checkpoint inserted room has no record");
            }
        }
    }
} // namespace wccmmud::runtime
