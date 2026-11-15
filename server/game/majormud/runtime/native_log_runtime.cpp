#include "native_log_runtime.hpp"

#include <ctime>
#include <string>

namespace wccmmud::runtime
{
    namespace
    {

        std::tm localNow()
        {
            const auto now = std::time(nullptr);
            std::tm result{};
#ifdef _WIN32
            localtime_s(&result, &now);
#else
            localtime_r(&now, &result);
#endif
            return result;
        }

        std::string formattedNow(const char *format)
        {
            const auto local = localNow();
            char buffer[16]{};
            std::strftime(buffer, sizeof buffer, format, &local);
            return buffer;
        }

    } // namespace

    NativeFileLogRuntime::~NativeFileLogRuntime()
    {
        for (const auto &[handle, file] : files_)
        {
            (void)handle;
            std::fclose(file);
        }
    }

    LogHandle NativeFileLogRuntime::openAppendText(std::string_view path)
    {
        const auto filename = std::string(path);
        auto *file = std::fopen(filename.c_str(), "at");
        if (!file)
        {
            return 0;
        }
        const auto handle = nextHandle_++;
        files_.emplace(handle, file);
        return handle;
    }

    void NativeFileLogRuntime::close(LogHandle handle)
    {
        const auto found = files_.find(handle);
        if (found == files_.end())
        {
            return;
        }
        std::fclose(found->second);
        files_.erase(found);
    }

    std::int32_t NativeFileLogRuntime::write(LogHandle handle, std::string_view text)
    {
        const auto found = files_.find(handle);
        if (found == files_.end())
        {
            return 0;
        }
        const auto count = std::fprintf(found->second, "%s", std::string(text).c_str());
        std::fflush(found->second);
        return count;
    }

    std::string NativeFileLogRuntime::currentDateText()
    {
        // Worldgroup ncdate(today()) uses MM/DD/YY.
        return formattedNow("%m/%d/%y");
    }

    std::string NativeFileLogRuntime::currentTimeText()
    {
        // Worldgroup nctime(now()) uses padded HH:MM:SS.
        return formattedNow("%H:%M:%S");
    }

} // namespace wccmmud::runtime
