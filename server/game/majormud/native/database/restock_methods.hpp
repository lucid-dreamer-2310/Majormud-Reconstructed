#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wccmmud
{

    struct RestockNode
    {
            std::uint32_t shop = 0;
            std::uint8_t slot = 0;
            std::uint32_t dueDate = 0;
            std::uint32_t dueTime = 0;
            RestockNode *next = nullptr;
    };

    struct RestockState
    {
            RestockNode *head = nullptr;     // DLL 0048bdc0
            RestockNode *freeList = nullptr; // DLL 0048bdc4
            std::vector<std::unique_ptr<RestockNode[]>> allocations;
    };

    class RestockRuntime : public BufferedGameOutput, public RandomSource
    {
        public:
            virtual void checkpoint(int phase) = 0; // FUN_0040af71 boundary
            virtual std::uint16_t today() = 0;
            virtual std::uint16_t now() = 0;
            virtual std::string formatDate(std::uint16_t packedDate) = 0;
            virtual std::string formatTime(std::uint16_t packedTime) = 0;
    };

    class RestockInitializationRuntime
    {
        public:
            virtual ~RestockInitializationRuntime() = default;
            virtual void initializeRestocking(std::uint32_t shopNumber) = 0;
    };

    // Original startup slice 0042ff69..0042ff8d; shared with the host bridge.
    void initialize_restocking_once(bool &initialized, RestockInitializationRuntime &runtime);
    // Original background_slow slice before 00421629. Counter comparison is signed.
    void slow_restock_tick(std::uint32_t &counter, RestockState &state, ShopRecords &shops, RestockRuntime &runtime);

    // Recovered names for FUN_0045b530 and FUN_0045b856.
    RestockNode *allocate_restock_node(RestockState &state);
    std::int32_t schedule_next_restock(RestockNode *node, std::int32_t intervalMinutes, RestockRuntime &runtime);

    void check_initiate_restocking(std::uint32_t shopNumber, RestockState &state, ShopRecords &shops,
                                   RestockRuntime &runtime);
    void restock_items(RestockState &state, ShopRecords &shops, RestockRuntime &runtime);
    void display_all_restocking_required(std::uint32_t shopNumber, const RestockState &state, ShopRecords &shops,
                                         RestockRuntime &runtime);

} // namespace wccmmud
