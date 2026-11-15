#pragma once
#include "dat_store.hpp"
#include <map>
#include <optional>
#include <set>

namespace wccmmud::runtime
{
    // Logical WCCMP002 storage, separate from the native room cache. Source bytes
    // are shared by all worlds; only written records acquire mutable copies.
    // Key 0 is one 8-byte unsigned field, NOT two independently ordered fields.
    class RoomTable
    {
        public:
            using Key = std::uint64_t;
            explicit RoomTable(const DatStore &source);

            static Key key(std::uint32_t map, std::uint32_t room)
            {
                return (Key(room) << 32) | map;
            }

            void reset();
            bool acquire(void *, std::size_t, const void *, std::size_t, int operation);
            bool absolute(void *, std::size_t, std::uint32_t);
            bool step(void *, std::size_t, int operation);
            std::uint32_t position() const;
            bool update(const void *, std::size_t);
            bool insert(const void *, std::size_t);
            void erase();

            const std::map<Key, RoomRecord> &changes() const
            {
                return changed_;
            }

            std::vector<Key> appendedKeys() const;
            std::vector<std::uint32_t> deletedPositions() const;
            void restore(const std::vector<RoomRecord> &records, const std::vector<Key> &appended,
                         const std::vector<std::uint32_t> &deleted);

        private:
            bool live(std::uint32_t) const;
            bool copy(void *, std::size_t, std::uint32_t) const;
            const DatStore &source_;
            std::vector<Key> physical_;
            std::size_t sourceCount_ = 0;
            std::map<Key, std::uint32_t> index_;
            std::map<Key, RoomRecord> changed_;
            std::optional<std::uint32_t> position_;
            std::optional<Key> logical_;
            bool writable_ = false;
    };
} // namespace wccmmud::runtime
