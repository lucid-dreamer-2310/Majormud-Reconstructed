#include "autoincrement_table.hpp"
#include "ordered_record_key.hpp"
#include <cstring>
#include <limits>
#include <stdexcept>

namespace wccmmud::runtime
{
    AutoincrementTable::AutoincrementTable(std::size_t size, unsigned width)
        : recordSize_(size), width_(width), mask_(width == 2 ? 0xffffu : 0xffffffffu),
          sign_(width == 2 ? 0x8000u : 0x80000000u)
    {
        if ((width != 2 && width != 4) || size < width)
        {
            throw std::invalid_argument("Unsupported autoincrement record layout");
        }
    }

    std::uint32_t AutoincrementTable::readKey(const void *bytes) const
    {
        const auto *p = static_cast<const unsigned char *>(bytes);
        std::uint32_t result = 0;
        for (unsigned i = 0; i < width_; ++i)
        {
            result |= std::uint32_t(p[i]) << (8 * i);
        }
        return result;
    }

    void AutoincrementTable::writeKey(void *bytes, std::uint32_t value) const
    {
        auto *p = static_cast<unsigned char *>(bytes);
        for (unsigned i = 0; i < width_; ++i)
        {
            p[i] = static_cast<unsigned char>(value >> (8 * i));
        }
    }

    std::uint32_t AutoincrementTable::magnitude(std::uint32_t value) const
    {
        value &= mask_;
        return value & sign_ ? (0u - value) & mask_ : value;
    }

    bool AutoincrementTable::contains(std::uint32_t key) const
    {
        return index_.count(magnitude(key)) != 0;
    }

    void AutoincrementTable::restore(Rows rows)
    {
        std::map<std::uint32_t, std::uint32_t> index;
        if (rows.size() >= std::numeric_limits<std::uint32_t>::max())
        {
            throw std::runtime_error("Content physical handles exhausted");
        }
        for (std::uint32_t i = 0; i < rows.size(); ++i)
        {
            if (rows[i].empty())
            {
                continue;
            }
            if (rows[i].size() != recordSize_)
            {
                throw std::runtime_error("Content record size mismatch");
            }
            const auto number = magnitude(readKey(rows[i].data()));
            if (!number || !index.emplace(number, i).second)
            {
                throw std::runtime_error("Zero or duplicate content key");
            }
        }
        rows_ = std::move(rows);
        index_ = std::move(index);
        position_.reset();
        logical_.reset();
        writable_ = deleted_ = false;
        keyBuffer_ = 0;
    }

    bool AutoincrementTable::live(std::uint32_t pos) const
    {
        return pos < rows_.size() && !rows_[pos].empty();
    }

    void AutoincrementTable::copy(void *bytes, std::size_t size, std::uint32_t pos) const
    {
        if (size > recordSize_)
        {
            throw std::runtime_error("Content record size mismatch");
        }
        if (bytes && size)
        {
            std::memcpy(bytes, rows_[pos].data(), size);
        }
    }

    int AutoincrementTable::absolute(void *bytes, std::size_t size, std::uint32_t pos)
    {
        if (!live(pos))
        {
            return 43;
        }
        copy(bytes, size, pos);
        position_ = pos;
        keyBuffer_ = readKey(rows_[pos].data());
        logical_ = magnitude(keyBuffer_);
        writable_ = true;
        deleted_ = false;
        return 0;
    }

    int AutoincrementTable::acquire(void *bytes, std::size_t size, const void *key, std::size_t keySize, int operation)
    {
        if (key)
        {
            if (keySize < width_)
            {
                throw std::runtime_error("Content lookup key too short");
            }
            keyBuffer_ = readKey(key);
        }
        const bool keyOnly = operation >= 55 && operation <= 63;
        if (keyOnly)
        {
            operation -= 50;
        }
        if (operation < 5 || operation > 13)
        {
            throw std::runtime_error("Unsupported content key operation");
        }
        auto sought = magnitude(keyBuffer_);
        if (operation == 6 || operation == 7)
        {
            if (!logical_ && !deleted_)
            {
                return 8;
            }
            // After DELETE, the original engine repositions using the supplied
            // key buffer. Otherwise failed seeks leave the logical anchor intact.
            if (!deleted_)
            {
                sought = *logical_;
            }
        }
        const auto found = select_record_key(index_, operation, sought);
        if (found == index_.end())
        {
            return operation == 5 ? 4 : 9;
        }
        absolute(keyOnly ? nullptr : bytes, keyOnly ? 0 : size, found->second);
        writable_ = !keyOnly;
        return 0;
    }

    int AutoincrementTable::step(void *bytes, std::size_t size, int operation)
    {
        if (operation != 24 && operation != 33 && operation != 34 && operation != 35)
        {
            throw std::runtime_error("Unsupported content physical step operation");
        }
        if ((operation == 24 || operation == 35) && !position_)
        {
            return 8;
        }
        const bool reverse = operation == 34 || operation == 35;
        const std::int64_t start = operation == 24   ? std::int64_t(*position_) + 1
                                   : operation == 35 ? std::int64_t(*position_) - 1
                                   : reverse         ? std::int64_t(rows_.size()) - 1
                                                     : 0;
        for (auto i = start; i >= 0 && i < std::int64_t(rows_.size()); i += reverse ? -1 : 1)
        {
            const auto pos = static_cast<std::uint32_t>(i);
            if (!live(pos))
            {
                continue;
            }
            copy(bytes, size, pos);
            position_ = pos;
            writable_ = true;
            logical_.reset();
            deleted_ = false; // STEP invalidates the keyed path.
            return 0;
        }
        return 9;
    }

    std::uint32_t AutoincrementTable::position() const
    {
        if (!position_ || !live(*position_))
        {
            throw std::runtime_error("Content absolute position is not established");
        }
        return *position_;
    }

    int AutoincrementTable::update(const void *bytes, std::size_t size)
    {
        if (!position_ || !live(*position_) || !writable_)
        {
            return 8;
        }
        if (!bytes || size != recordSize_)
        {
            throw std::runtime_error("Content record size mismatch");
        }
        auto &row = rows_[*position_];
        if (magnitude(readKey(bytes)) != magnitude(readKey(row.data())))
        {
            return 10;
        }
        std::memcpy(row.data(), bytes, size); // Sign-only changes do not alter the key.
        return 0;
    }

    int AutoincrementTable::insert(void *bytes, std::size_t size)
    {
        if (!bytes || size != recordSize_)
        {
            throw std::runtime_error("Content record size mismatch");
        }
        auto raw = readKey(bytes);
        if (!raw)
        {
            raw = (index_.empty() ? 1u : index_.rbegin()->first + 1u) & mask_;
        }
        const auto key = magnitude(raw);
        if (index_.count(key))
        {
            return 5;
        }
        if (rows_.size() >= std::numeric_limits<std::uint32_t>::max())
        {
            throw std::runtime_error("Content physical handles exhausted");
        }
        const auto pos = static_cast<std::uint32_t>(rows_.size());
        const auto *first = static_cast<const unsigned char *>(bytes);
        rows_.emplace_back(first, first + size);
        writeKey(rows_.back().data(), raw);
        writeKey(bytes, raw);
        index_.emplace(key, pos);
        position_ = pos;
        logical_ = key;
        keyBuffer_ = raw;
        writable_ = true;
        deleted_ = false;
        return 0;
    }

    int AutoincrementTable::erase()
    {
        if (!position_ || !live(*position_) || !writable_)
        {
            return 8;
        }
        index_.erase(magnitude(readKey(rows_[*position_].data())));
        rows_[*position_].clear();
        writable_ = false;
        deleted_ = true;
        return 0;
    }
} // namespace wccmmud::runtime
