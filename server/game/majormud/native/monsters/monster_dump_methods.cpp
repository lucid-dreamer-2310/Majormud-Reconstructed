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

void appendMonster(std::ostream &stream, const MonsterRecord &monster)
{
    stream << monster.number << '|' << monster.templateId << '|' << static_cast<std::int32_t>(monster.levelAt08) << '|'
           << monster.roomNumber << '|' << monster.mapNumber << '|' << monsterName(monster) << '\n';
}

} // namespace

void dump_active_monsters(std::uint16_t maximumCacheSlot, GameRecordCaches &caches, RecordDatabase &database,
                          const std::filesystem::path &path)
{
    std::ofstream dump(path, std::ios::trunc);
    if (!dump)
    {
        return;
    }

    for (std::uint32_t slot = 1; slot <= maximumCacheSlot; ++slot)
    {
        const auto *monster = caches.mem_get_monster(static_cast<std::uint16_t>(slot));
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
