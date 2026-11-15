#include "update_logical_source.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#endif

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace wccmmud::runtime
{
    namespace
    {
        constexpr std::size_t kHeaderLength = 80;
        constexpr std::size_t kRecordLength = 2020;
        constexpr std::array<char, 8> kMagic{{'M', 'M', 'U', 'P', 'D', '0', '0', '1'}};
        using Digest = std::array<std::uint8_t, 32>;

        std::uint32_t readDword(const std::uint8_t *source)
        {
            return std::uint32_t(source[0]) | (std::uint32_t(source[1]) << 8) | (std::uint32_t(source[2]) << 16) |
                   (std::uint32_t(source[3]) << 24);
        }

#ifdef _WIN32
        class Sha256 final
        {
            public:
                Sha256()
                {
                    if (BCryptOpenAlgorithmProvider(&algorithm_, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
                    {
                        throw std::runtime_error("Windows SHA-256 provider is unavailable");
                    }
                    try
                    {
                        DWORD length = 0, returned = 0;
                        if (BCryptGetProperty(algorithm_, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&length),
                                              sizeof length, &returned, 0) < 0 ||
                            returned != sizeof length || length == 0)
                        {
                            throw std::runtime_error("Windows SHA-256 object length failed");
                        }
                        object_.resize(length);
                        if (BCryptCreateHash(algorithm_, &hash_, object_.data(), length, nullptr, 0, 0) < 0)
                        {
                            throw std::runtime_error("Windows SHA-256 hash creation failed");
                        }
                    }
                    catch (...)
                    {
                        BCryptCloseAlgorithmProvider(algorithm_, 0);
                        algorithm_ = nullptr;
                        throw;
                    }
                }

                ~Sha256()
                {
                    if (hash_)
                    {
                        BCryptDestroyHash(hash_);
                    }
                    if (algorithm_)
                    {
                        BCryptCloseAlgorithmProvider(algorithm_, 0);
                    }
                }

                Sha256(const Sha256 &) = delete;
                Sha256 &operator=(const Sha256 &) = delete;

                void append(const std::uint8_t *data, std::size_t length)
                {
                    while (length)
                    {
                        const auto chunk =
                            static_cast<ULONG>(std::min<std::size_t>(length, std::numeric_limits<ULONG>::max()));
                        if (BCryptHashData(hash_, const_cast<PUCHAR>(data), chunk, 0) < 0)
                        {
                            throw std::runtime_error("Windows SHA-256 update failed");
                        }
                        data += chunk;
                        length -= chunk;
                    }
                }

                Digest finish()
                {
                    Digest result{};
                    if (BCryptFinishHash(hash_, result.data(), static_cast<ULONG>(result.size()), 0) < 0)
                    {
                        throw std::runtime_error("Windows SHA-256 finish failed");
                    }
                    return result;
                }

            private:
                BCRYPT_ALG_HANDLE algorithm_ = nullptr;
                BCRYPT_HASH_HANDLE hash_ = nullptr;
                std::vector<std::uint8_t> object_;
        };

        Digest hashFile(const std::filesystem::path &path)
        {
            std::ifstream input(path, std::ios::binary);
            if (!input)
            {
                throw std::runtime_error("Could not open pending update DAT");
            }
            Sha256 hash;
            std::array<std::uint8_t, 65536> chunk{};
            while (input)
            {
                input.read(reinterpret_cast<char *>(chunk.data()), chunk.size());
                const auto size = input.gcount();
                if (size > 0)
                {
                    hash.append(chunk.data(), static_cast<std::size_t>(size));
                }
            }
            if (!input.eof())
            {
                throw std::runtime_error("Could not read pending update DAT");
            }
            return hash.finish();
        }

        Digest hashBytes(const std::vector<std::uint8_t> &bytes)
        {
            Sha256 hash;
            hash.append(bytes.data(), bytes.size());
            return hash.finish();
        }
#endif
    } // namespace

    bool loadUpdateLogicalSource(const std::filesystem::path &dat, const std::filesystem::path &sidecar,
                                 std::vector<UpdateImportRecord> &records, std::string &error)
    {
        records.clear();
        error.clear();
#ifndef _WIN32
        (void)dat;
        (void)sidecar;
        error = "Update logical source requires Windows SHA-256";
        return false;
#else
        try
        {
            std::ifstream source(sidecar, std::ios::binary);
            if (!source)
            {
                throw std::runtime_error("Pending update logical source is missing");
            }
            std::array<std::uint8_t, kHeaderLength> header{};
            source.read(reinterpret_cast<char *>(header.data()), header.size());
            if (source.gcount() != static_cast<std::streamsize>(header.size()) ||
                !std::equal(kMagic.begin(), kMagic.end(), header.begin()))
            {
                throw std::runtime_error("Pending update logical source header differs");
            }
            const auto width = readDword(header.data() + 8);
            const auto count = readDword(header.data() + 12);
            if (width != kRecordLength)
            {
                throw std::runtime_error("Pending update logical record length differs");
            }
            const auto payloadSize = std::uint64_t(count) * kRecordLength;
            if (payloadSize > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max()) ||
                std::filesystem::file_size(sidecar) != kHeaderLength + payloadSize)
            {
                throw std::runtime_error("Pending update logical source size/count differs");
            }
            Digest expectedDat{}, expectedRows{};
            std::copy_n(header.begin() + 16, expectedDat.size(), expectedDat.begin());
            std::copy_n(header.begin() + 48, expectedRows.size(), expectedRows.begin());
            if (hashFile(dat) != expectedDat)
            {
                throw std::runtime_error("Pending update DAT differs from logical source");
            }
            std::vector<std::uint8_t> raw(static_cast<std::size_t>(payloadSize));
            source.read(reinterpret_cast<char *>(raw.data()), static_cast<std::streamsize>(raw.size()));
            if (source.gcount() != static_cast<std::streamsize>(raw.size()) || hashBytes(raw) != expectedRows)
            {
                throw std::runtime_error("Pending update logical rows differ from source digest");
            }
            records.resize(count);
            for (std::size_t index = 0; index < count; ++index)
            {
                std::memcpy(records[index].bytes.data(), raw.data() + index * kRecordLength, kRecordLength);
            }
            return true;
        }
        catch (const std::exception &failure)
        {
            records.clear();
            error = failure.what();
            return false;
        }
#endif
    }

} // namespace wccmmud::runtime
