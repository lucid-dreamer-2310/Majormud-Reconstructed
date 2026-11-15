#include "monster_usage_report.hpp"

#include <cstdint>
#include <fstream>
#include <string>

namespace wccmmud
{
    namespace
    {

        // The DLL multiplies in 32 bits (low DWORD of the product), divides unsigned, and skips the division when the
        // part is zero. A zero whole with a nonzero part is a native divide fault (node count against a zero last
        // number).
        std::uint32_t percent(std::uint32_t part, std::uint32_t whole)
        {
            return part == 0 || whole == 0 ? 0 : (part * 100u) / whole;
        }

        // Native %d prints the 32-bit value as signed.
        std::string signedText(std::uint32_t value)
        {
            return std::to_string(static_cast<std::int32_t>(value));
        }

    } // namespace

    void report_active_monster_usage(const UniqueMonsterNumberState &state, MonsterUsageReportRuntime &runtime,
                                     const std::filesystem::path &dumpPath)
    {
        const auto maximum = runtime.lastActiveMonsterNumber();
        const auto databaseUses = state.databaseAllocations;
        const auto nodeUses = state.recycledAllocations;
        const std::uint32_t totalUses = databaseUses + nodeUses; // 32-bit wrap as the DLL adds
        const auto databasePercent = percent(databaseUses, totalUses);
        const auto nodePercent = percent(nodeUses, totalUses);
        const auto nodeCount = static_cast<std::uint32_t>(state.releasedNumbers.size());
        const auto nodeCountPercent = percent(nodeCount, maximum);

        std::ofstream dump(dumpPath, std::ios::app);
        if (dump)
        {
            dump << "Ran at " << runtime.currentDateText() << ' ' << runtime.currentTimeText() << ":\n"
                 << "STATS:\tMax Active: " << signedText(maximum) << " Last Unique: " << signedText(state.lastIssued)
                 << '\n'
                 << "\tDb Usage: " << signedText(databaseUses) << " (" << signedText(databasePercent)
                 << "%)\n\tNode Usage: " << signedText(nodeUses) << " (" << signedText(nodePercent)
                 << "%)\nNode Count: " << signedText(nodeCount) << '\n';
            if (nodeCount != 0)
            {
                dump << "Head: " << state.releasedNumbers.front() << " Current: " << state.releasedNumbers.back()
                     << '\n';
            }
            dump << "List:";
            for (std::size_t index = 0; index < nodeCount; ++index)
            {
                dump << signedText(state.releasedNumbers[index]);
                if (index + 1 < nodeCount)
                {
                    dump << "->";
                }
            }
            dump << '\n';
        }

        runtime.append("Active Monster Usage Stats:\r");
        runtime.append("Max Active: " + signedText(maximum) + " Last Unique: " + signedText(state.lastIssued) + "\r");
        runtime.append("Db Usage: " + signedText(databaseUses) + " (" + signedText(databasePercent) + "%)\r");
        runtime.append("Node Usage: " + signedText(nodeUses) + " (" + signedText(nodePercent) + "%)\r");
        runtime.append("Node Count: " + signedText(nodeCount) + " (" + signedText(nodeCountPercent) + "%)\r");
        if (nodeCount != 0)
        {
            runtime.append("Head: " + std::to_string(state.releasedNumbers.front()) +
                           " Current: " + std::to_string(state.releasedNumbers.back()) + "\r");
        }
        runtime.tell_user(runtime.currentUser());
    }

} // namespace wccmmud
