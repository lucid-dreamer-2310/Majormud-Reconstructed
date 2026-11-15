#include "monster_quickreferences.hpp"

#include <cstring>

namespace wccmmud
{
    namespace
    {
        static_assert(sizeof(MonsterQuickReference) == 12);
        static_assert(offsetof(MonsterQuickReference, group) == 4);
        static_assert(offsetof(MonsterQuickReference, generation) == 8);

        template <class Value>
        void writeWord(MonsterQuickReferenceState &state, MonsterQuickReferenceStore &store, std::uint32_t fieldOffset,
                       Value value)
        {
            const auto offset = state.count * 12u + fieldOffset;
            auto *table = state.tableBinding ? state.tableBinding : state.entries.data();
            const auto word = value();
            if (offset <= sizeof(state.entries) - sizeof(word))
            {
                std::memcpy(reinterpret_cast<unsigned char *>(table) + offset, &word, sizeof(word));
            }
            else
            {
                store.writeOutsideQuickReferenceTable(table, offset, word);
            }
        }
    } // namespace

    // 004601ec. Btrieve operations 0x21 and 0x18 are the initial and subsequent
    // steps through the selected known-monster table.
    void load_monster_quickreferences(MonsterQuickReferenceState &state, MonsterQuickReferenceStore &store)
    {
        auto &record = store.argumentBuffer();
        store.selectKnownMonsterTable();
        if (!store.stepKnownMonster(record, 0x21))
        {
            // The DLL deliberately leaves the old count and entries intact when
            // the initial step fails.
            store.resetSelectedTable();
            return;
        }

        state.count = 0;
        bool exhausted = false;
        // Native JL is signed. High-bit counts continue, and the LEA/store address
        // arithmetic wraps at DWORD width, including INT_MIN aliasing entry zero.
        while (!exhausted && (state.count < 2000u || (state.count & 0x80000000u)))
        {
            writeWord(state, store, 0u, [&] { return record.number; });
            writeWord(state, store, 4u,
                      [&] { return static_cast<std::uint32_t>(static_cast<std::int32_t>(record.groupAt54)); });
            writeWord(state, store, 8u, [&] { return static_cast<std::uint32_t>(record.generationAt5C); });
            ++state.count;
            exhausted = !store.stepKnownMonster(record, 0x18);
        }
        store.resetSelectedTable();
    }

} // namespace wccmmud
