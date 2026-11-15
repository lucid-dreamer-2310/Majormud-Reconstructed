#pragma once

#include "fullscreen_host_methods.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace wccmmud
{

    using InvalidGlobalNames = std::array<const char *, 10>;

    // 00404e2d. Null entries are skipped, matching the ten nullable DLL globals.
    bool invalid_global(const char *command, const InvalidGlobalNames &invalidNames, TextPrimitives &text);

    class GlobalCommandRuntime : public FullscreenHostRuntime, public TextPrimitives
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(std::size_t index) const = 0;
            virtual void rstrin() = 0;
            // Implements the native overlapping strcpy(margv[0], margv[index]).
            virtual void copyArgumentToInput(std::size_t index) = 0;
            virtual void parsin() = 0;
            virtual const InvalidGlobalNames &invalidGlobalNames() const = 0;
            // WGS _usrptr +0, distinct from the DLL's 00479104 per-user flags.
            virtual std::uint32_t &currentHostFlags() = 0;
            virtual int globalHandlerCount() const = 0;
            virtual int callGlobalHandler(int index) = 0;
            virtual void injectCarriageReturn() = 0;
    };

    // 004697a8. The second native command argument is unused by the body.
    bool cmd_global(PlayerRecord *player, GlobalCommandRuntime &runtime);

} // namespace wccmmud
