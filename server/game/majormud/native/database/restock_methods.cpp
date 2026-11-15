#include "restock_methods.hpp"

#include <algorithm>
#include <new>
#include <string>

namespace wccmmud
{
    namespace
    {

        void addStock(ShopRecord &shop, std::size_t slot)
        {
            shop.currentStock[slot] = static_cast<std::uint16_t>(shop.currentStock[slot] + shop.restockAmounts[slot]);
            if (shop.currentStock[slot] > shop.maximumStock[slot])
            {
                shop.currentStock[slot] = shop.maximumStock[slot];
            }
        }

    } // namespace

    void initialize_restocking_once(bool &initialized, RestockInitializationRuntime &runtime)
    {
        if (initialized)
        {
            return;
        }
        for (std::uint32_t shop = 0; shop < 200; ++shop)
        {
            runtime.initializeRestocking(shop);
        }
        initialized = true;
    }

    void slow_restock_tick(std::uint32_t &counter, RestockState &state, ShopRecords &shops, RestockRuntime &runtime)
    {
        ++counter;
        if (counter > 20 && counter < 0x80000000u)
        {
            counter = 0;
            restock_items(state, shops, runtime);
        }
    }

    // 0045b530. The DLL allocates zeroed batches of sixty 20-byte nodes.
    RestockNode *allocate_restock_node(RestockState &state)
    {
        if (!state.freeList)
        {
            try
            {
                auto allocation = std::make_unique<RestockNode[]>(60);
                for (std::size_t index = 0; index < 59; ++index)
                {
                    allocation[index].next = &allocation[index + 1];
                }
                auto *first = allocation.get();
                state.allocations.push_back(std::move(allocation));
                state.freeList = first;
            }
            catch (const std::bad_alloc &)
            {
                return nullptr;
            }
        }
        auto *node = state.freeList;
        state.freeList = node->next;
        node->next = nullptr;
        return node;
    }

    // 0045b856. Date rollover deliberately assumes 31-day months and performs
    // only one day/month correction after the bounded time-normalization loops.
    std::int32_t schedule_next_restock(RestockNode *node, std::int32_t intervalMinutes, RestockRuntime &runtime)
    {
        if (!node)
        {
            return 1;
        }
        std::uint32_t date = runtime.today();
        const auto packedTime = static_cast<std::uint32_t>(runtime.now());
        std::uint32_t hour = packedTime >> 11;
        std::uint32_t minute = (packedTime - (hour << 11)) >> 5;

        const auto hoursToAdd = intervalMinutes / 60;
        const auto minutesToAdd = intervalMinutes - hoursToAdd * 60;
        minute += static_cast<std::uint32_t>(minutesToAdd);
        for (std::uint32_t count = 0; minute > 59 && count < 1000; ++count)
        {
            minute -= 60;
            ++hour;
        }
        hour += static_cast<std::uint32_t>(hoursToAdd);
        std::uint32_t days = 0;
        for (std::uint32_t count = 0; hour > 23 && count < 1000; ++count)
        {
            hour -= 24;
            ++days;
        }

        if (days != 0)
        {
            auto year = date >> 9;
            auto month = (date - (year << 9)) >> 5;
            auto day = date - (year << 9) - (month << 5) + days;
            if (day > 31)
            {
                day -= 31;
                ++month;
            }
            if (month > 12)
            {
                month -= 12;
                ++year;
            }
            date = (year << 9) + (month << 5) + day;
        }
        node->dueDate = date;
        node->dueTime = (hour << 11) + (minute << 5);
        if (intervalMinutes < 1)
        {
            intervalMinutes = 1;
        }
        return intervalMinutes * 60;
    }

    // 0045b58c. Zero-interval entries restock immediately. Timed entries always
    // get a new node, even if another node for the same shop/slot already exists.
    void check_initiate_restocking(std::uint32_t shopNumber, RestockState &state, ShopRecords &shops,
                                   RestockRuntime &runtime)
    {
        auto *shop = shops.get_shop_data(shopNumber);
        if (!shop || shop->typeAtCC == 11)
        {
            return;
        }
        for (std::size_t slot = 0; slot < 20; ++slot)
        {
            if (shop->itemIds[slot] == 0)
            {
                continue;
            }
            const auto interval = shop->restockIntervalMinutes[slot];
            if (interval == 0)
            {
                if (shop->currentStock[slot] < shop->maximumStock[slot])
                {
                    if (runtime.genrdn(1, 100) < shop->restockChances[slot])
                    {
                        addStock(*shop, slot);
                        shop->dirtyAt1DC = 1;
                    }
                }
                else if (shop->currentStock[slot] > shop->maximumStock[slot])
                {
                    shop->currentStock[slot] = shop->maximumStock[slot];
                    shop->dirtyAt1DC = 1;
                }
                continue;
            }

            if (shop->currentStock[slot] > shop->maximumStock[slot])
            {
                shop->currentStock[slot] = shop->maximumStock[slot];
                shop->dirtyAt1DC = 1;
            }
            const auto delay = runtime.genrdn(1, std::max<std::uint16_t>(interval, 2));
            auto *node = allocate_restock_node(state);
            if (!node)
            {
                continue;
            }
            node->shop = shopNumber;
            node->slot = static_cast<std::uint8_t>(slot);
            node->next = state.head;
            state.head = node;
            schedule_next_restock(node, delay, runtime);
        }
    }

    // 0045b6f6. Due nodes are retained and rescheduled; missing and type-11 shops
    // are left due and will be examined again on the next pass.
    void restock_items(RestockState &state, ShopRecords &shops, RestockRuntime &runtime)
    {
        const auto date = static_cast<std::uint32_t>(runtime.today());
        const auto time = static_cast<std::uint32_t>(runtime.now());
        runtime.checkpoint(12);
        auto *node = state.head;
        for (std::size_t visited = 0; node && visited < 1000; ++visited, node = node->next)
        {
            if (node->dueDate > date || (node->dueTime > time && node->dueDate >= date))
            {
                continue;
            }
            auto *shop = shops.get_shop_data(node->shop);
            if (!shop || shop->typeAtCC == 11)
            {
                continue;
            }
            const auto slot = static_cast<std::size_t>(node->slot);
            if (shop->currentStock[slot] < shop->maximumStock[slot] &&
                runtime.genrdn(1, 100) < shop->restockChances[slot])
            {
                shop->dirtyAt1DC = 1;
                addStock(*shop, slot);
            }
            schedule_next_restock(node, shop->restockIntervalMinutes[slot], runtime);
        }
        runtime.checkpoint(11);
    }

    // 0045b95e. A nonzero filter loads one shop once so item IDs can be included.
    void display_all_restocking_required(std::uint32_t shopNumber, const RestockState &state, ShopRecords &shops,
                                         RestockRuntime &runtime)
    {
        const auto *shop = shopNumber == 0 ? nullptr : shops.get_shop_data(shopNumber);
        runtime.checkpoint(12);
        runtime.append("Stocking Info for shop " + std::to_string(static_cast<std::int32_t>(shopNumber)) + ":\r");
        std::int32_t displayed = 0;
        auto *node = state.head;
        for (std::size_t visited = 0; node && visited < 2000; ++visited, node = node->next)
        {
            if (shopNumber != 0 && node->shop != shopNumber)
            {
                continue;
            }
            ++displayed;
            const auto time = runtime.formatTime(static_cast<std::uint16_t>(node->dueTime));
            const auto date = runtime.formatDate(static_cast<std::uint16_t>(node->dueDate));
            // Native prf boundaries: "     [%d] %s %s ", optional "(%d)", then "\r".
            runtime.append("     [" + std::to_string(node->slot) + "] " + date + " " + time + " ");
            if (shop)
            {
                runtime.append("(" + std::to_string(static_cast<std::int32_t>(shop->itemIds[node->slot])) + ")");
            }
            runtime.append("\r");
            runtime.tell_user(runtime.currentUser());
        }
        if (displayed > 0)
        {
            runtime.append("     Total I2R: " + std::to_string(displayed) + "\r");
            runtime.tell_user(runtime.currentUser());
            runtime.clrprf();
        }
    }

} // namespace wccmmud
