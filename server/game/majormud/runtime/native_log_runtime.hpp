#pragma once

#include "logging_methods.hpp"

#include <cstdio>
#include <map>

namespace wccmmud::runtime
{

    // File and clock services for the reconstructed DLL's MMLog routine.
    class NativeFileLogRuntime final : public NativeLogRuntime
    {
        public:
            ~NativeFileLogRuntime() override;
            LogHandle openAppendText(std::string_view path) override;
            void close(LogHandle handle) override;
            std::int32_t write(LogHandle handle, std::string_view text) override;
            std::string currentDateText() override;
            std::string currentTimeText() override;

        private:
            std::map<LogHandle, std::FILE *> files_;
            LogHandle nextHandle_ = 1;
    };

} // namespace wccmmud::runtime
