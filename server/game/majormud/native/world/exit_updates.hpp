#pragma once

#include "character_methods.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace wccmmud
{

    // Semantic form of the DLL's 20-byte node. The native countdown occupies only
    // the low byte at +0xc; the three unused bytes are intentionally omitted.
    struct ExitUpdateEntry
    {
            std::uint32_t room = 0;
            std::uint32_t map = 0;
            std::uint32_t exit = 0;
            std::int8_t countdown = 0;
            ExitUpdateEntry *next = nullptr;
    };

    struct ExitUpdateQueue
    {
            ExitUpdateEntry *freeList = nullptr;
            ExitUpdateEntry *head = nullptr;
            ExitUpdateEntry *tail = nullptr;
            std::vector<std::unique_ptr<ExitUpdateEntry[]>> allocations;
            std::int32_t tickInterval = 0; // DLL DAT_004884c0
    };

    // Recovered semantic names for FUN_0044f3d4 and FUN_0044f444.
    ExitUpdateEntry *allocate_exit_update(ExitUpdateQueue &queue);
    void recycle_exit_update(ExitUpdateEntry *entry, ExitUpdateQueue &queue);

    class ExitUpdateScheduler
    {
        public:
            virtual ~ExitUpdateScheduler() = default;
            virtual void scheduleBackgroundExitUpdate(std::int32_t delay) = 0;
    };

    void add_exit_to_list(std::uint32_t room, std::uint32_t map, std::uint32_t exit, std::int32_t countdown,
                          ExitUpdateQueue &queue, ExitUpdateScheduler &scheduler);

    class ExitBackgroundRuntime : public RoomBroadcast, public RoomRecords, public ExitUpdateScheduler
    {
        public:
            virtual void appendDirectionFormat(std::string_view format, std::string_view direction) = 0;
    };

    void background_update_exits(ExitUpdateQueue &queue, MessageCache &messages, ExitBackgroundRuntime &runtime);

} // namespace wccmmud
