#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace wccmmud
{

    using LogHandle = std::uintptr_t;

    struct NativeLogState
    {
            std::string mmLogPath = "wccmmud.log"; // configured at DLL initialization
            LogHandle mmLog = 0;                   // DLL 00490974
            LogHandle errorLog = 0;                // DLL 00490978
            std::array<char, 500> mmBuffer{};      // DLL 0049c84c
            std::array<char, 500> errorBuffer{};   // DLL 0049ca40
    };

    class NativeLogRuntime
    {
        public:
            virtual ~NativeLogRuntime() = default;
            virtual LogHandle openAppendText(std::string_view path) = 0;
            virtual void close(LogHandle handle) = 0;
            virtual std::int32_t write(LogHandle handle, std::string_view text) = 0;
            virtual std::string currentDateText() = 0;
            virtual std::string currentTimeText() = 0;
    };

    // Recovered semantic names for FUN_00476d84/FUN_00476daa and
    // FUN_00476e3c/FUN_00476e62.
    LogHandle open_mm_log(NativeLogState &state, NativeLogRuntime &runtime);
    // The original no-op close leaves EAX untouched; callers that observe its
    // return pass their incoming register value explicitly.
    std::uint32_t close_mm_log(NativeLogState &state, NativeLogRuntime &runtime, std::uint32_t incomingEax = 0);
    LogHandle open_error_log(NativeLogState &state, NativeLogRuntime &runtime);
    // The no-op close preserves incoming EAX; the wrong-stream close clears it.
    std::uint32_t close_error_log_native(NativeLogState &state, NativeLogRuntime &runtime,
                                         std::uint32_t incomingEax = 0);

    std::int32_t MMLog(NativeLogState &state, NativeLogRuntime &runtime, const char *format, ...);
    std::int32_t ErrorLog(NativeLogState &state, NativeLogRuntime &runtime, const char *format, ...);
    void append_item_display_debug(std::string_view message, NativeLogRuntime &runtime);

} // namespace wccmmud
