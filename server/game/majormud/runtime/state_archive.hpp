#pragma once

#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace wccmmud::runtime
{
    // Local checkpoint encoding, independent of the original Btrieve file layout.
    // Fixed-width packed records are copied verbatim; pointers are never encoded.
    class StateWriter
    {
        public:
            template <class T> void value(const T &value)
            {
                static_assert(std::is_trivially_copyable_v<T>);
                raw(&value, sizeof value);
            }

            void raw(const void *source, std::size_t size)
            {
                if (size == 0)
                {
                    return;
                }
                const auto *first = static_cast<const unsigned char *>(source);
                bytes.insert(bytes.end(), first, first + size);
            }

            void block(const std::vector<unsigned char> &data)
            {
                count(data.size());
                raw(data.data(), data.size());
            }

            void text(std::string_view text)
            {
                count(text.size());
                raw(text.data(), text.size());
            }

            void count(std::size_t size)
            {
                if (size > 0xffffffffu)
                {
                    throw std::runtime_error("Local checkpoint is too large");
                }
                value(static_cast<std::uint32_t>(size));
            }

            std::vector<unsigned char> bytes;
    };

    class StateReader
    {
        public:
            explicit StateReader(const std::vector<unsigned char> &bytes) : bytes_(bytes)
            {
            }

            template <class T> T value()
            {
                static_assert(std::is_trivially_copyable_v<T>);
                T result{};
                raw(&result, sizeof result);
                return result;
            }

            void raw(void *target, std::size_t size)
            {
                if (size > bytes_.size() - position_)
                {
                    throw std::runtime_error("Truncated local checkpoint");
                }
                if (size != 0)
                {
                    std::memcpy(target, bytes_.data() + position_, size);
                }
                position_ += size;
            }

            std::uint32_t count(std::uint32_t maximum)
            {
                const auto result = value<std::uint32_t>();
                if (result > maximum)
                {
                    throw std::runtime_error("Oversized local checkpoint field");
                }
                return result;
            }

            std::vector<unsigned char> block(std::uint32_t maximum)
            {
                const auto size = count(maximum);
                if (size > bytes_.size() - position_)
                {
                    throw std::runtime_error("Truncated checkpoint block");
                }
                std::vector<unsigned char> result(bytes_.begin() + position_, bytes_.begin() + position_ + size);
                position_ += size;
                return result;
            }

            std::string text(std::uint32_t maximum)
            {
                const auto data = block(maximum);
                return std::string(data.begin(), data.end());
            }

            void finish() const
            {
                if (position_ != bytes_.size())
                {
                    throw std::runtime_error("Unexpected trailing checkpoint bytes");
                }
            }

        private:
            const std::vector<unsigned char> &bytes_;
            std::size_t position_ = 0;
    };
} // namespace wccmmud::runtime
