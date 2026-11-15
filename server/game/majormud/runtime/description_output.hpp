#pragma once

#include <cstdio>
#include <cstdint>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace wccmmud::runtime
{

    // Model prf's pending buffer separately from bytes already sent by tell_user.
    template <typename Runtime> class DescriptionOutput : public Runtime
    {
        public:
            using TextSink = std::function<void(std::string_view, int)>;
            using ErrorSink = std::function<void(std::string_view, std::string_view, int)>;

            explicit DescriptionOutput(TextSink textSink = {}, ErrorSink errorSink = {})
                : textSink_(std::move(textSink)), errorSink_(std::move(errorSink))
            {
            }

            int currentUser() const override
            {
                return 0;
            }

            void append(std::string_view text) override
            {
                pending_.append(text);
            }

            void tell_user(int user) override
            {
                if (textSink_)
                {
                    textSink_(pending_, user);
                }
                sent_ += pending_;
                pending_.clear();
            }

            void clrprf() override
            {
                pending_.clear();
            }

            void tell_room(std::uint32_t, std::uint32_t, int, int, int, std::uint8_t, std::uint8_t,
                           std::uint8_t) override
            {
                // LOOK descriptions have no room broadcast in these native methods.
                pending_.clear();
            }

            void setTerminalTextSwitch(int, int) override
            {
            }

            void internalError(std::string_view message, int user)
            {
                if (errorSink_)
                {
                    errorSink_(pending_, message, user);
                    pending_.clear();
                    return;
                }
                throw std::runtime_error(std::string(message));
            }

            void configurePagination(int, int, int, int, std::string_view)
            {
            }

            char lastOutputByte() const
            {
                return pending_.empty() ? '\0' : pending_.back();
            }

            void appendFormattedLongText(std::string_view format, const char *value)
            {
                appendNameFormat(format, value);
            }

            void appendNameFormat(std::string_view format, const char *value)
            {
                const std::string owned(format);
                const auto length = std::snprintf(nullptr, 0, owned.c_str(), value);
                if (length <= 0)
                {
                    return;
                }
                std::string text(static_cast<std::size_t>(length), '\0');
                std::snprintf(text.data(), text.size() + 1, owned.c_str(), value);
                append(text);
            }

            std::string output() const
            {
                return sent_ + pending_;
            }

        private:
            TextSink textSink_;
            ErrorSink errorSink_;
            std::string pending_;
            std::string sent_;
    };

} // namespace wccmmud::runtime
