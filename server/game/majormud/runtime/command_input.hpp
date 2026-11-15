#pragma once
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace wccmmud::runtime
{
    // WG MAJORBBS.C parsin/rstrin: only literal spaces separate words. Parsing
    // replaces each word's first following space with NUL; restoration changes
    // all but the final word end back to a space without moving margv pointers.
    class CommandInput
    {
        public:
            explicit CommandInput(const std::string &line = {})
            {
                assign(line);
            }

            void assign(const std::string &line)
            {
                assignRaw(line);
                parse();
            }

            // WG strcpy(input, ...) precedes parsin; keep these operations separate.
            void assignRaw(std::string_view line)
            {
                bytes_.assign(line);
            }

            int count() const
            {
                return static_cast<int>(offsets_.size());
            }

            char *argument(std::size_t index)
            {
                return bytes_.data() + (index < offsets_.size() ? offsets_[index] : bytes_.size());
            }

            const char *argument(std::size_t index) const
            {
                return bytes_.c_str() + (index < offsets_.size() ? offsets_[index] : bytes_.size());
            }

            const char *input() const
            {
                return bytes_.c_str();
            }

            char *mutableInput()
            {
                return bytes_.data();
            }

            void restore()
            {
                for (std::size_t i = 0; i + 1 < ends_.size(); ++i)
                {
                    bytes_[ends_[i]] = ' ';
                }
            }

            void parse()
            {
                offsets_.clear();
                ends_.clear();
                std::size_t cursor = 0;
                for (;;)
                {
                    while (cursor < bytes_.size() && bytes_[cursor] == ' ')
                    {
                        ++cursor;
                    }
                    if (cursor == bytes_.size() || bytes_[cursor] == '\0')
                    {
                        break;
                    }
                    offsets_.push_back(cursor);
                    while (cursor < bytes_.size() && bytes_[cursor] != ' ' && bytes_[cursor] != '\0')
                    {
                        ++cursor;
                    }
                    ends_.push_back(cursor);
                    if (cursor == bytes_.size() || bytes_[cursor] == '\0')
                    {
                        return;
                    }
                    bytes_[cursor++] = '\0';
                }
                // A trailing run of spaces is removed through the buffer's end.
                // A natural NUL after a word returns above, preserving any bytes after it.
                if (!ends_.empty())
                {
                    std::fill(bytes_.begin() + ends_.back(), bytes_.end(), '\0');
                }
            }

        private:
            std::string bytes_;
            std::vector<std::size_t> offsets_;
            std::vector<std::size_t> ends_;
    };
} // namespace wccmmud::runtime
