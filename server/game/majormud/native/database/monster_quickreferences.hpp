#pragma once

#include "game_records.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace wccmmud
{

    struct MonsterQuickReference
    {
            std::uint32_t number = 0;
            std::int32_t group = 0;
            std::uint32_t generation = 0;
    };

    struct MonsterQuickReferenceState
    {
            std::array<MonsterQuickReference, 2000> entries{};
            std::uint32_t count = 0; // Native DWORD 004790EC, including callback mutations.
            // Native 004790F0 is a pointer, not inline table storage. A supplied
            // binding is reread at each DWORD store; null selects owned entries.
            MonsterQuickReference *tableBinding = nullptr;
    };

    class MonsterQuickReferenceStore
    {
        public:
            virtual ~MonsterQuickReferenceStore() = default;
            // The native root captures imported arglist before selecting the table.
            // Providers own this buffer; selection/step callbacks may replace their
            // binding without changing the reference already retained by the root.
            virtual KnownMonsterRecord &argumentBuffer() = 0;
            // Preserve signed-index/DWORD-address behavior without dereferencing
            // outside an owned C++ array. The provider owns these native heap writes;
            // byteOffset is the wrapped count*12 + field offset, not a signed index.
            virtual void writeOutsideQuickReferenceTable(MonsterQuickReference *table, std::uint32_t byteOffset,
                                                         std::uint32_t value) = 0;
            virtual void selectKnownMonsterTable() = 0;
            virtual bool stepKnownMonster(KnownMonsterRecord &record, std::uint16_t operation) = 0;
            virtual void resetSelectedTable() = 0;
    };

    void load_monster_quickreferences(MonsterQuickReferenceState &state, MonsterQuickReferenceStore &store);

} // namespace wccmmud
