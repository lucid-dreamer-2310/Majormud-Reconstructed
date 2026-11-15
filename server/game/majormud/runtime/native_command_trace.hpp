#pragma once

#include "game_methods.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace wccmmud::runtime
{

    // Per-user debug output around the unchanged native text-action loops.
    // The caller applies the original diagnostic-byte gate before passing this in.
    class HostCommandTrace final : public CommandTrace
    {
        public:
            HostCommandTrace(std::function<void(std::string_view)> append, std::function<void(int)> tell,
                             std::function<std::string_view()> input = {})
                : append_(std::move(append)), tell_(std::move(tell)), input_(std::move(input))
            {
            }

            void actionLine(int user, int lineNumber, std::string_view line) override
            {
                append_("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
                append_("Line " + std::to_string(lineNumber) + ":" + std::string(line) + "\r");
                tell_(user);
            }

            void inputPattern(int user, std::string_view pattern) override
            {
                append_("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
                append_("Checking for " + std::string(input_ ? input_() : std::string_view{}) + " in " +
                        std::string(pattern) + "\r");
                tell_(user);
            }

        private:
            std::function<void(std::string_view)> append_;
            std::function<void(int)> tell_;
            std::function<std::string_view()> input_;
    };

} // namespace wccmmud::runtime
