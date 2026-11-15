#pragma once

namespace wccmmud::runtime
{

    // Production-host-lifetime state for the supplied Worldgroup profan() contract.
    // The standalone host owns one shared WorldRuntime; independent WorldRuntime
    // instances intentionally keep separate state.
    // lastMatch() is a borrowed pointer into the most recent matching input and,
    // like WG pfnptr, is not cleared by a later clean call.
    class ProfanityFilter
    {
        public:
            int match(const char *text) noexcept;

            const char *lastMatch() const noexcept
            {
                return lastMatch_;
            }

        private:
            const char *lastMatch_ = nullptr;
    };

} // namespace wccmmud::runtime
