#pragma once

#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace wccmmud::runtime
{
    // Host integration failure, distinct from a recovered game rejection. The
    // transport can report this without changing native flags or rolling back
    // partial game operations. It is never an original MajorMUD output string.
    class NativeDependencyError : public std::logic_error
    {
        public:
            using std::logic_error::logic_error;
    };

    // A path on which the original process terminates (for example galfree of a
    // caller's static EDI). Production aborts, as the original did. A behavior
    // check may install a handler that throws, so the output produced before the
    // fatal point can be asserted and later cases still run. A handler must not
    // return; if it does, the process aborts anyway.
    using NativeFatalHandler = void (*)(const char *reason);

    inline NativeFatalHandler &nativeFatalHandler()
    {
        static NativeFatalHandler handler = nullptr;
        return handler;
    }

    inline NativeFatalHandler setNativeFatalHandler(NativeFatalHandler handler)
    {
        const auto previous = nativeFatalHandler();
        nativeFatalHandler() = handler;
        return previous;
    }

    [[noreturn]] inline void native_fatal(const char *reason)
    {
        if (const auto handler = nativeFatalHandler())
        {
            handler(reason);
        }
        std::fprintf(stderr, "native fatal: %s\n", reason);
        std::abort();
    }
} // namespace wccmmud::runtime
