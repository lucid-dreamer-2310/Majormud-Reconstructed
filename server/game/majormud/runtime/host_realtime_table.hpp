#pragma once
#include "scheduler_methods.hpp"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>

namespace wccmmud::runtime
{
    // Supplied Worldgroup 3.30 GCOMMLIB/RTKICK.C. Counters are slots in allocation
    // order, not a sorted queue. A callback can reuse or extend the table mid-pass.
    class HostRealtimeTable
    {
        public:
            void schedule(std::int32_t delay, KickCallback callback)
            {
                for (auto &entry : entries_)
                {
                    if (entry.remaining == 0)
                    {
                        entry = {static_cast<std::uint32_t>(delay), callback};
                        return;
                    }
                }
                const auto index = entries_.size();
                entries_.resize(index + 20);
                entries_[index] = {static_cast<std::uint32_t>(delay), callback};
            }

            void oneSecond(const std::function<void()> &beforeCallback)
            {
                for (std::size_t index = 0; index < entries_.size(); ++index)
                {
                    if (disabled)
                    {
                        return;
                    }
                    if (entries_[index].remaining != 0 && --entries_[index].remaining == 0)
                    {
                        // Host clingo=0 / clrprf occur only for a dispatched host kick.
                        // Do not retain a vector reference across a reentrant callback.
                        beforeCallback();
                        entries_[index].callback();
                    }
                }
            }

            void reset()
            {
                entries_.clear();
                disabled = false;
            }

            std::size_t scheduledCount(KickCallback callback) const
            {
                return static_cast<std::size_t>(std::count_if(
                    entries_.begin(), entries_.end(),
                    [=](const Entry &entry) { return entry.remaining != 0 && entry.callback == callback; }));
            }

            bool disabled = false;

        private:
            struct Entry
            {
                    std::uint32_t remaining = 0;
                    KickCallback callback = nullptr;
            };

            std::vector<Entry> entries_;
    };
} // namespace wccmmud::runtime
