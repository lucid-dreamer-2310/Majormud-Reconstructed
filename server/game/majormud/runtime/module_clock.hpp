#pragma once

#include "host_realtime_table.hpp"
#include "module_init_methods.hpp"
#include <array>
#include <functional>
#include <stdexcept>
#include <utility>

namespace wccmmud::runtime
{

    // One owner for the WG timer table and native callback dispatch context.
    // Gameplay callbacks remain in the recovered methods and their existing adapters.
    class ModuleClock final : public ModuleScheduleRuntime
    {
        public:
            using Handler = std::function<void(ModuleScheduledTask, KickCallback)>;

            ModuleClock(BackgroundState &background, Handler handler, std::function<void()> beforeHostCallback)
                : background_(background), handler_(std::move(handler)),
                  beforeHostCallback_(std::move(beforeHostCallback))
            {
                background_.systemCycle = &systemCycle_;
            }

            ~ModuleClock()
            {
                if (background_.systemCycle == &systemCycle_)
                {
                    background_.systemCycle = nullptr;
                }
            }

            ModuleClock(const ModuleClock &) = delete;
            ModuleClock &operator=(const ModuleClock &) = delete;

            void initialize(const ModuleSchedulerIntervals &intervals)
            {
                schedule_background_tasks(intervals, *this);
            }

            void scheduleHostTask(std::int32_t delay, ModuleScheduledTask task) override
            {
                host_.schedule(delay, callback(task));
            }

            void scheduleModuleTask(std::int32_t delay, ModuleScheduledTask task) override
            {
                my_rtkick(delay, callback(task), background_.kicks);
            }

            void scheduleHostKick(std::int32_t delay, KickCallback target)
            {
                host_.schedule(delay, target);
            }

            // A standalone host dependency failure can interrupt background_fast
            // after it increments the private tick but before its native ready-bit
            // clear. Settle that one cycle before allowing WG timer debt to continue.
            std::size_t pendingHostCount(KickCallback target) const
            {
                return host_.scheduledCount(target);
            }

            std::size_t pendingPrivateCount(KickCallback target) const
            {
                std::size_t count = 0;
                for (auto *node = background_.kicks.head; node; node = node->next)
                {
                    if (node->callback == target)
                    {
                        ++count;
                    }
                }
                return count;
            }

            void recoverFailedFast(std::int32_t delay, KickCallback target, std::size_t countBefore)
            {
                systemCycle_.flags &= ~std::uint32_t{1};
                if (pendingHostCount(target) <= countBefore)
                {
                    scheduleHostKick(delay, target);
                }
            }

            void recoverFailedPrivate(std::int32_t delay, KickCallback target, std::size_t countBefore)
            {
                // The executing node remains in the queue until perform_kicks returns.
                // Compare with the entry count so pre-existing duplicate callbacks do
                // not conceal a missing rearm from this invocation.
                if (pendingPrivateCount(target) <= countBefore)
                {
                    my_rtkick(delay, target, background_.kicks);
                }
            }

            // The transport supplies one complete system-cycle opportunity per update.
            // Timer debt is consumed afterward, without manufacturing extra system cycles.
            void update(std::uint32_t elapsedMilliseconds, const std::function<void()> &poll)
            {
                Scope current(*this);
                majormud_syscyc(systemCycle_);
                poll();
                milliseconds_ += elapsedMilliseconds;
                sourceTicker_ = static_cast<std::uint16_t>(sourceTicker_ + milliseconds_ / 1000);
                milliseconds_ %= 1000;
                while (lastTicker_ != sourceTicker_)
                {
                    ++lastTicker_;
                    ++longTick_;
                    host_.oneSecond(beforeHostCallback_);
                }
            }

            void setDisabled(bool value)
            {
                host_.disabled = value;
            }

            std::uint32_t hostTicks() const
            {
                return longTick_;
            }

            std::uint16_t ticker() const
            {
                return lastTicker_;
            }

            SystemCycleState &systemCycle()
            {
                return systemCycle_;
            }

            static KickCallback callback(ModuleScheduledTask task)
            {
                const auto index = static_cast<std::size_t>(task);
                if (index >= callbacks_.size())
                {
                    throw std::out_of_range("Unknown module task");
                }
                return callbacks_[index];
            }

        private:
            template <ModuleScheduledTask Task> static void dispatch()
            {
                if (!active_)
                {
                    throw std::logic_error("Module callback has no active clock");
                }
                active_->handler_(Task, callback(Task));
            }

            struct Scope
            {
                    ModuleClock *previous;

                    explicit Scope(ModuleClock &value) : previous(active_)
                    {
                        active_ = &value;
                    }

                    ~Scope()
                    {
                        active_ = previous;
                    }
            };

            inline static thread_local ModuleClock *active_ = nullptr;
            inline static constexpr std::array<KickCallback, 9> callbacks_{
                dispatch<ModuleScheduledTask::backgroundFast>,
                dispatch<ModuleScheduledTask::backgroundMonsterCreate>,
                dispatch<ModuleScheduledTask::backgroundOther>,
                dispatch<ModuleScheduledTask::backgroundSlow>,
                dispatch<ModuleScheduledTask::backgroundMedium>,
                dispatch<ModuleScheduledTask::backgroundEnergy>,
                dispatch<ModuleScheduledTask::backgroundInactivity>,
                dispatch<ModuleScheduledTask::preloadAndGenerateBuffers>,
                dispatch<ModuleScheduledTask::backgroundSaveBuffers>};
            BackgroundState &background_;
            Handler handler_;
            std::function<void()> beforeHostCallback_;
            HostRealtimeTable host_;
            SystemCycleState systemCycle_;
            std::uint64_t milliseconds_ = 0;
            std::uint16_t sourceTicker_ = 0;
            std::uint16_t lastTicker_ = 0;
            std::uint32_t longTick_ = 0;
    };
} // namespace wccmmud::runtime
