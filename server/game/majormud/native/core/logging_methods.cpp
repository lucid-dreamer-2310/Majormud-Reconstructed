#include "logging_methods.hpp"

#include <cstdarg>
#include <cstdio>

namespace wccmmud
{
    namespace
    {

        void format_message(std::array<char, 500> &destination, const char *format, std::va_list arguments)
        {
            if (!format)
            {
                destination[0] = '\0';
                return;
            }
            std::vsnprintf(destination.data(), destination.size(), format, arguments);
            destination.back() = '\0';
        }

        void write_timestamp(LogHandle handle, NativeLogRuntime &runtime)
        {
            // 00476df3/00476eab: now/nctime precedes today/ncdate. Original fprintf
            // emits one header after both calls, preserving the boundary at rollover.
            const auto time = runtime.currentTimeText();
            const auto date = runtime.currentDateText();
            runtime.write(handle, date + " " + time + ":");
        }

    } // namespace

    // 00476d84 (FUN_00476d84).
    LogHandle open_mm_log(NativeLogState &state, NativeLogRuntime &runtime)
    {
        if (state.mmLog != 0)
        {
            close_mm_log(state, runtime);
        }
        state.mmLog = runtime.openAppendText(state.mmLogPath);
        return state.mmLog;
    }

    // 00476daa (FUN_00476daa).
    std::uint32_t close_mm_log(NativeLogState &state, NativeLogRuntime &runtime, std::uint32_t incomingEax)
    {
        if (state.mmLog == 0)
        {
            return incomingEax;
        }
        runtime.close(state.mmLog);
        state.mmLog = 0;
        return 0;
    }

    // 00476dc7 (_MMLog).
    std::int32_t MMLog(NativeLogState &state, NativeLogRuntime &runtime, const char *format, ...)
    {
        if (state.mmLog == 0)
        {
            open_mm_log(state, runtime);
        }
        if (state.mmLog == 0)
        {
            return 0;
        }

        std::va_list arguments;
        va_start(arguments, format);
        format_message(state.mmBuffer, format, arguments);
        va_end(arguments);

        write_timestamp(state.mmLog, runtime);
        return runtime.write(state.mmLog, state.mmBuffer.data());
    }

    // 00476e3c (FUN_00476e3c).
    LogHandle open_error_log(NativeLogState &state, NativeLogRuntime &runtime)
    {
        if (state.errorLog != 0)
        {
            close_error_log_native(state, runtime);
        }
        state.errorLog = runtime.openAppendText("MMErrors.log");
        return state.errorLog;
    }

    // 00476e62 (FUN_00476e62).  The original tests errorLog but closes mmLog,
    // leaves mmLog nonzero, and then clears errorLog.  Keep that defect visible.
    std::uint32_t close_error_log_native(NativeLogState &state, NativeLogRuntime &runtime, std::uint32_t incomingEax)
    {
        if (state.errorLog == 0)
        {
            return incomingEax;
        }
        runtime.close(state.mmLog);
        state.errorLog = 0;
        return 0;
    }

    // 00476e7f (_ErrorLog).  The DLL formats errorBuffer, then mistakenly writes
    // mmBuffer to the error stream.  The translation intentionally does the same.
    std::int32_t ErrorLog(NativeLogState &state, NativeLogRuntime &runtime, const char *format, ...)
    {
        if (state.errorLog == 0)
        {
            open_error_log(state, runtime);
        }
        if (state.errorLog == 0)
        {
            return 0;
        }

        std::va_list arguments;
        va_start(arguments, format);
        format_message(state.errorBuffer, format, arguments);
        va_end(arguments);

        write_timestamp(state.errorLog, runtime);
        return runtime.write(state.errorLog, state.mmBuffer.data());
    }

    // 0043d005. The diagnostic item listing opens and closes this file for every
    // line and prefixes the caller's already formatted text with its old unit name.
    void append_item_display_debug(std::string_view message, NativeLogRuntime &runtime)
    {
        const auto handle = runtime.openAppendText("nrddebug.out");
        const auto terminator = message.find('\0');
        const auto length = terminator == std::string_view::npos ? message.size() : terminator;
        std::string line = "ljndisp.c: ";
        if (length != 0)
        {
            line.append(message.data(), length);
        }
        // The original does not branch on fopen's result: it calls fprintf and,
        // if that returns, fclose. This runtime preserves the service sequence but
        // safely ignores a zero handle instead of invoking CRT undefined behavior.
        runtime.write(handle, line);
        runtime.close(handle);
    }

} // namespace wccmmud
