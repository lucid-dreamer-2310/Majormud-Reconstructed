#pragma once

#include "related_methods.hpp"

#include <cstdint>
#include <filesystem>
#include <string>

namespace wccmmud
{

    class MonsterUsageReportRuntime : public BufferedGameOutput
    {
        public:
            virtual std::uint32_t lastActiveMonsterNumber() = 0;
            virtual std::string currentDateText() = 0;
            virtual std::string currentTimeText() = 0;
    };

    // 00429e4a. Reports the active-monster number allocator's list and counters.
    void report_active_monster_usage(const UniqueMonsterNumberState &state, MonsterUsageReportRuntime &runtime,
                                     const std::filesystem::path &dumpPath = "listdmp.txt");

} // namespace wccmmud
