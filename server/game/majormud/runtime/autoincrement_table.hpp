#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace wccmmud::runtime
{
    // Logical fixed records with one Btrieve type-15 key at offset zero. This
    // models the bounded original 6.15 operations in the saved key probe, not its
    // disk pages, locks or multi-client transactions. Physical handles are local
    // row indices; tombstones retain all other handles across a checkpoint.
    class AutoincrementTable
    {
        public:
            using Bytes = std::vector<unsigned char>;
            using Rows = std::vector<Bytes>;
            AutoincrementTable(std::size_t recordSize, unsigned keyWidth);

            std::size_t recordSize() const
            {
                return recordSize_;
            }

            unsigned keyWidth() const
            {
                return width_;
            }

            const Rows &rows() const
            {
                return rows_;
            }

            void restore(Rows rows);
            // Status codes are native Btrieve results. The DFA adapter decides which
            // statuses are ordinary misses and which require its diagnostic service.
            int acquire(void *, std::size_t, const void *, std::size_t, int operation);
            int absolute(void *, std::size_t, std::uint32_t);
            int step(void *, std::size_t, int operation);
            int update(const void *, std::size_t);
            int insert(void *, std::size_t);
            int erase();
            std::uint32_t position() const;

            std::uint32_t keyBuffer() const
            {
                return keyBuffer_;
            }

            bool contains(std::uint32_t rawKey) const;

        private:
            std::uint32_t readKey(const void *) const;
            void writeKey(void *, std::uint32_t) const;
            std::uint32_t magnitude(std::uint32_t) const;
            bool live(std::uint32_t) const;
            void copy(void *, std::size_t, std::uint32_t) const;
            std::size_t recordSize_;
            unsigned width_;
            std::uint32_t mask_, sign_, keyBuffer_ = 0;
            Rows rows_;
            std::map<std::uint32_t, std::uint32_t> index_;
            std::optional<std::uint32_t> position_, logical_;
            bool writable_ = false, deleted_ = false;
    };
} // namespace wccmmud::runtime
