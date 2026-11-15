#pragma once
#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <unistd.h>
#endif
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>

namespace wccmmud::host
{
    // Explicit standalone policy: capture every native envelope locally, including
    // support@WCC. No external route, mailbox lookup, retry task or attachment copy.
    // 1 means this capture was durably written, never that remote mail was delivered.
    class MailCapture
    {
        public:
            explicit MailCapture(std::filesystem::path directory) : directory_(std::move(directory))
            {
            }

            static std::string hex(const void *data, std::size_t count)
            {
                const auto *bytes = static_cast<const unsigned char *>(data);
                std::string out;
                out.reserve(count * 2);
                for (std::size_t i = 0; i < count; ++i)
                {
                    out += "0123456789abcdef"[bytes[i] >> 4];
                    out += "0123456789abcdef"[bytes[i] & 15];
                }
                return out;
            }

            static std::string json(std::string_view text)
            {
                std::string out = "\"";
                for (unsigned char c : text)
                {
                    if (c == '"' || c == '\\')
                    {
                        out += '\\';
                        out += c;
                    }
                    else if (c < 32 || c >= 127)
                    {
                        out += "\\u00";
                        out += "0123456789abcdef"[c >> 4];
                        out += "0123456789abcdef"[c & 15];
                    }
                    else
                    {
                        out += c;
                    }
                }
                return out + '"';
            }

            std::int32_t send(std::uint8_t *header, std::uint32_t size, const char *body,
                              const char *attachment) noexcept
            {
                if (!header || size != 0x2a0 || !body)
                {
                    return -1; // GMEERR
                }
                if (attachment)
                {
                    return -11; // GMEIVA; module normally passes NULL.
                }
                try
                {
                    const auto field = [&](std::size_t offset, std::size_t length)
                    {
                        const auto *p = reinterpret_cast<const char *>(header + offset);
                        std::size_t n = 0;
                        while (n < length && p[n])
                        {
                            ++n;
                        }
                        return std::string(p, n);
                    };
                    const std::string data =
                        "{\n  \"schema\": 1,\n  \"delivery\": \"local-capture-only\",\n  \"sender\": " +
                        json(field(0x12, 256)) + ",\n  \"recipient\": " + json(field(0x112, 256)) +
                        ",\n  \"subject\": " + json(field(0x212, 0x7a)) + ",\n  \"header_hex\": \"" +
                        hex(header, size) + "\",\n  \"body_hex\": \"" + hex(body, std::strlen(body)) +
                        "\",\n  \"body\": " + json(body) + ",\n  \"attachment\": null\n}\n";
                    std::error_code error;
                    std::filesystem::create_directories(directory_, error);
                    if (error)
                    {
                        std::cerr << "Local mail capture failed: " << error.message() << '\n';
                        return -1;
                    }
#ifdef _WIN32
                    FILETIME ft{};
                    GetSystemTimeAsFileTime(&ft);
                    const auto stamp = (std::uint64_t(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
                    const auto stem = std::to_string(stamp) + "-" + std::to_string(GetCurrentProcessId()) + "-" +
                                      std::to_string(++sequence_);
#else
                    const auto stamp = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                           std::chrono::system_clock::now().time_since_epoch())
                                           .count();
                    const auto stem =
                        std::to_string(stamp) + "-" + std::to_string(getpid()) + "-" + std::to_string(++sequence_);
#endif
                    const auto pending = directory_ / (stem + ".pending"), final = directory_ / (stem + ".json");
#ifdef _WIN32
                    const HANDLE file = CreateFileW(pending.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                                    FILE_ATTRIBUTE_NORMAL, nullptr);
                    if (file == INVALID_HANDLE_VALUE)
                    {
                        return failure("create");
                    }
                    DWORD written = 0;
                    const bool stored =
                        WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
                        written == data.size() && FlushFileBuffers(file);
                    const bool closed = CloseHandle(file) != 0;
                    if (!stored || !closed)
                    {
                        return failure("write/flush/close");
                    }
                    if (!MoveFileExW(pending.c_str(), final.c_str(), MOVEFILE_WRITE_THROUGH))
                    {
                        return failure("publish");
                    }
#else
                    const int file = open(pending.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
                    if (file < 0)
                    {
                        return failure("create");
                    }
                    std::size_t offset = 0;
                    while (offset < data.size())
                    {
                        const auto count = write(file, data.data() + offset, data.size() - offset);
                        if (count < 0 && errno == EINTR)
                        {
                            continue;
                        }
                        if (count <= 0)
                        {
                            close(file);
                            return failure("write");
                        }
                        offset += static_cast<std::size_t>(count);
                    }
                    const bool stored = fsync(file) == 0;
                    const bool closed = close(file) == 0;
                    if (!stored || !closed)
                    {
                        return failure("flush/close");
                    }
                    if (rename(pending.c_str(), final.c_str()) != 0)
                    {
                        return failure("publish");
                    }
                    const int directoryFile = open(directory_.c_str(), O_RDONLY | O_DIRECTORY);
                    if (directoryFile < 0)
                    {
                        return failure("open directory");
                    }
                    const bool published = fsync(directoryFile) == 0;
                    const bool directoryClosed = close(directoryFile) == 0;
                    if (!published || !directoryClosed)
                    {
                        return failure("flush directory");
                    }
#endif
                    return 1;
                }
                catch (const std::exception &error)
                {
                    std::cerr << "Local mail capture failed: " << error.what() << '\n';
                    return -1;
                }
                catch (...)
                {
                    return -1;
                }
            }

        private:
            static std::int32_t failure(const char *operation)
            {
#ifdef _WIN32
                std::cerr << "Local mail capture failed during " << operation << " (Windows " << GetLastError()
                          << ")\n";
#else
                std::cerr << "Local mail capture failed during " << operation << " (errno " << errno << ")\n";
#endif
                return -1;
            }

            std::filesystem::path directory_;
            std::uint64_t sequence_ = 0;
    };
} // namespace wccmmud::host
