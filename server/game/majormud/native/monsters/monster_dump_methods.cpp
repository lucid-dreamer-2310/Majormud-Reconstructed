#include "monster_dump_methods.hpp"

#include <algorithm>
#include <fstream>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        std::string_view monsterName(const MonsterRecord &monster)
        {
            const auto *end = std::find(std::begin(monster.name), std::end(monster.name), '\0');
            return {monster.name, static_cast<std::size_t>(end - monster.name)};
        }

        // The DLL prints the first five DWORDs in record order (%lu|%lu|%d|%lu|%lu): map (+0x0c) before room (+0x10).
        void appendMonster(std::ostream &stream, const MonsterRecord &monster)
        {
            stream << monster.number << '|' << monster.templateId << '|' << static_cast<std::int32_t>(monster.levelAt08)
                   << '|' << monster.mapNumber << '|' << monster.roomNumber << '|' << monsterName(monster) << '\n';
        }

    } // namespace

    void dump_active_monsters(std::int32_t maximumCacheSlot, GameRecordCaches &caches, RecordDatabase &database,
                              const std::filesystem::path &path)
    {
        dump_active_monsters(
            maximumCacheSlot, [&caches](std::uint16_t slot) { return caches.mem_get_monster(slot); }, database, path);
    }

    // A null slot or failed open would be dereferenced by the DLL; both are skipped here. The DLL also prints the first
    // table row before testing the first step, so an empty table prints its uninitialised buffer; no row is printed
    // here.
    void dump_active_monsters(std::int32_t maximumCacheSlot, const MonsterSlotLookup &memGetMonster,
                              RecordDatabase &database, const std::filesystem::path &path)
    {
        std::ofstream dump(path, std::ios::trunc);
        if (!dump)
        {
            return;
        }

        for (std::int32_t slot = 1; slot <= maximumCacheSlot; ++slot) // signed DWORD 00482c60
        {
            const auto *monster = memGetMonster(static_cast<std::uint16_t>(slot));
            if (!monster)
            {
                continue;
            }
            dump << slot << '|';
            appendMonster(dump, *monster);
        }
        dump << "\n\n";

        MonsterRecord record{};
        database.dfaSetBlk(RecordTable::monster);
        for (bool found = database.dfaStepLock(&record, sizeof record, 0x21, 0); found;
             found = database.dfaStepLock(&record, sizeof record, 0x18, 0))
        {
            appendMonster(dump, record);
        }
        database.dfaRstBlk();
    }

} // namespace wccmmud
