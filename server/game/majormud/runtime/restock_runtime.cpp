#include "restock_runtime.hpp"
#include "player_command_runtime.hpp"
#include "world_runtime.hpp"
#include "host_date.hpp"
#include "mail_runtime.hpp"
#include "native_dependency.hpp"
#include <ctime>

namespace wccmmud::runtime
{
    namespace
    {
        class StockRuntime final : public RestockRuntime, public RestockInitializationRuntime
        {
            public:
                StockRuntime(WorldRuntime &world, RandomSource &random, PlayerCommandHost *host = nullptr)
                    : world_(world), random_(random), host_(host)
                {
                }

                void initializeRestocking(std::uint32_t shop) override
                {
                    check_initiate_restocking(shop, world_.restocks, world_, *this);
                }

                void checkpoint(int phase) override
                {
                    updateNativeDiagnosticPhase(world_, phase, currentUser());
                }

                std::int32_t genrdn(std::int32_t lower, std::int32_t upper) override
                {
                    return random_.genrdn(lower, upper);
                }

                std::uint16_t today() override
                {
                    return packHostDate(localNow());
                }

                std::uint16_t now() override
                {
                    return packHostTime(localNow());
                }

                std::string formatDate(std::uint16_t date) override
                {
                    return formatEuropeanHostDate(date);
                }

                std::string formatTime(std::uint16_t time) override
                {
                    return formatHostTime(time);
                }

                int currentUser() const override
                {
                    return host_ ? static_cast<int>(host_->currentUser) : 0;
                }

                void append(std::string_view) override
                {
                    throw NativeDependencyError("Background restocking unexpectedly wrote output");
                }

                void tell_user(int) override
                {
                    throw NativeDependencyError("Background restocking unexpectedly sent output");
                }

                void clrprf() override
                {
                    throw NativeDependencyError("Background restocking unexpectedly cleared output");
                }

            private:
                static std::tm localNow()
                {
                    const auto time = std::time(nullptr);
                    std::tm value{};
#ifdef _WIN32
                    if (localtime_s(&value, &time) != 0)
                    {
                        throw NativeDependencyError("Restocking host clock unavailable");
                    }
#else
                    if (!localtime_r(&time, &value))
                    {
                        throw NativeDependencyError("Restocking host clock unavailable");
                    }
#endif
                    return value;
                }

                WorldRuntime &world_;
                RandomSource &random_;
                PlayerCommandHost *host_;
        };
    } // namespace

    std::unique_ptr<RestockRuntime> makeWorldRestockRuntime(WorldRuntime &world, RandomSource &random,
                                                            PlayerCommandHost &host)
    {
        return std::make_unique<StockRuntime>(world, random, &host);
    }

    void initializeWorldRestocking(WorldRuntime &world, RandomSource &random)
    {
        StockRuntime runtime(world, random);
        initialize_restocking_once(world.restockingInitialized, runtime);
    }

    void initializeWorldRestockingShop(WorldRuntime &world, RandomSource &random, std::uint32_t shop)
    {
        StockRuntime runtime(world, random);
        runtime.initializeRestocking(shop);
    }

    void tickWorldRestocking(WorldRuntime &world, RandomSource &random)
    {
        StockRuntime runtime(world, random);
        slow_restock_tick(world.slowRestockCounter, world.restocks, world, runtime);
    }
} // namespace wccmmud::runtime
