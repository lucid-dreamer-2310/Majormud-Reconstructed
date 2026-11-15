#pragma once

#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace wccmmud::runtime
{

    // Host-side adapter for Worldgroup TFSCAN's single-file text scan. It keeps
    // the original state transitions (TFSBGN/TFSBOF/TFSLIN/TFSEOF/TFSDUN).
    class TfsTextReader
    {
        public:
            bool open(const std::filesystem::path &directory, const char *fileName);
            bool readLine();

            int state() const
            {
                return state_;
            }

            std::string_view line() const
            {
                return line_;
            }

            bool matchPrefix(const char *prefix, std::string_view &suffix) const;
            void abort();

        private:
            bool refillTextBuffer();
            bool nextPhysicalLine();

            std::ifstream file_;
            // CW3220MT fopen("rt") installs a 512-byte buffer before fgets framing.
            std::array<char, 512> textBuffer_{};
            std::size_t textPosition_ = 0;
            std::size_t textLength_ = 0;
            bool textEof_ = false;
            std::string line_;
            int state_ = 0;
    };

} // namespace wccmmud::runtime
