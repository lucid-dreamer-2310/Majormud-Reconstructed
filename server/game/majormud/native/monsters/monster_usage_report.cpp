#include "monster_usage_report.hpp"

#include <cstdint>
#include <fstream>
#include <string>

namespace wccmmud
{
namespace
{

std::uint32_t percent(std::uint64_t part, std::uint64_t whole)
{
    return whole == 0 ? 0 : static_cast<std::uint32_t>(part * 100 / whole);
}

} // namespace

void report_active_monster_usage(const UniqueMonsterNumberState &state, MonsterUsageReportRuntime &runtime,
                                 const std::filesystem::path &dumpPath)
{
    const auto maximum = runtime.lastActiveMonsterNumber();
    const auto databaseUses = state.databaseAllocations;
    const auto nodeUses = state.recycledAllocations;
    const auto totalUses = static_cast<std::uint64_t>(databaseUses) + nodeUses;
    const auto databasePercent = percent(databaseUses, totalUses);
    const auto nodePercent = percent(nodeUses, totalUses);
    const auto nodeCount = state.releasedNumbers.size();
    const auto nodeCountPercent = percent(nodeCount, maximum);

    std::ofstream dump(dumpPath, std::ios::app);
    if (dump)
    {
        dump << "Ran at " << runtime.currentDateText() << ' ' << runtime.currentTimeText() << ":\n"
             << "STATS:\tMax Active: " << maximum << " Last Unique: " << state.lastIssued << '\n'
             << "\tDb Usage: " << databaseUses << " (" << databasePercent << "%)\n\tNode Usage: " << nodeUses << " ("
             << nodePercent << "%)\nNode Count: " << nodeCount << '\n';
        if (nodeCount != 0)
        {
            dump << "Head: " << state.releasedNumbers.front() << " Current: " << state.releasedNumbers.back() << '\n';
        }
        dump << "List:";
        for (std::size_t index = 0; index < nodeCount; ++index)
        {
            dump << state.releasedNumbers[index];
            if (index + 1 < nodeCount)
            {
                dump << "->";
            }
        }
        dump << '\n';
    }

    runtime.append("Active Monster Usage Stats:\r");
    runtime.append("Max Active: " + std::to_string(maximum) + " Last Unique: " + std::to_string(state.lastIssued) +
                   "\r");
    runtime.append("Db Usage: " + std::to_string(databaseUses) + " (" + std::to_string(databasePercent) + "%)\r");
    runtime.append("Node Usage: " + std::to_string(nodeUses) + " (" + std::to_string(nodePercent) + "%)\r");
    runtime.append("Node Count: " + std::to_string(nodeCount) + " (" + std::to_string(nodeCountPercent) + "%)\r");
    if (nodeCount != 0)
    {
        runtime.append("Head: " + std::to_string(state.releasedNumbers.front()) +
                       " Current: " + std::to_string(state.releasedNumbers.back()) + "\r");
    }
    runtime.tell_user(runtime.currentUser());
}

} // namespace wccmmud
