#include "tfs_text_reader.hpp"
#include "host_text.hpp"

#include <algorithm>
#include <cctype>

namespace wccmmud::runtime
{

    bool TfsTextReader::open(const std::filesystem::path &directory, const char *fileName)
    {
        abort();
        if (!fileName || !*fileName)
        {
            return false;
        }
        const std::filesystem::path name = std::filesystem::u8path(fileName);
        // DAT filenames are supplied by the game, but do not let them escape the
        // configured content directory in the lightweight host.
        if (name.is_absolute() || name.has_parent_path())
        {
            return false;
        }
        file_.open(directory / name, std::ios::binary);
        if (!file_.is_open())
        {
            return false;
        }
        state_ = 1; // TFSBGN
        return true;
    }

    bool TfsTextReader::refillTextBuffer()
    {
        textPosition_ = textLength_ = 0;
        while (!textEof_)
        {
            file_.read(textBuffer_.data(), textBuffer_.size());
            auto count = static_cast<std::size_t>(file_.gcount());
            if (count == 0)
            {
                return false;
            }

            // Original CRT read at 00408E88 stops at Ctrl-Z before removing CRs.
            const auto marker = std::find(textBuffer_.begin(), textBuffer_.begin() + count, '\x1a');
            if (marker != textBuffer_.begin() + count)
            {
                count = static_cast<std::size_t>(marker - textBuffer_.begin());
                textEof_ = true;
                if (count == 0)
                {
                    return false;
                }
            }
            if (textBuffer_[count - 1] == '\r')
            {
                // Native quirk: replace a final CR with one physical lookahead
                // byte, even after finding Ctrl-Z. That byte is not checked for
                // Ctrl-Z again. Preserve this ordering and the 512-byte boundary.
                const auto next = file_.get();
                if (next != std::char_traits<char>::eof())
                {
                    textBuffer_[count - 1] = static_cast<char>(next);
                }
            }
            const auto end = std::remove(textBuffer_.begin(), textBuffer_.begin() + count, '\r');
            textLength_ = static_cast<std::size_t>(end - textBuffer_.begin());
            if (textLength_ != 0)
            {
                return true;
            }
        }
        return false;
    }

    bool TfsTextReader::nextPhysicalLine()
    {
        line_.clear();
        // MAXTFS=129: fgets consumes at most 128 translated bytes, including LF.
        for (int count = 0; count < 128; ++count)
        {
            if (textPosition_ == textLength_ && !refillTextBuffer())
            {
                break;
            }
            const auto ch = textBuffer_[textPosition_++];
            line_.push_back(ch);
            if (ch == '\n')
            {
                break;
            }
        }
        if (line_.empty())
        {
            return false;
        }
        // WG removes the final LF and depads the visible first-NUL C string.
        depadText(line_);
        return true;
    }

    bool TfsTextReader::readLine()
    {
        line_.clear();
        switch (state_)
        {
        case 1: // TFSBGN -> TFSBOF, without a line
            state_ = 2;
            return true;
        case 2: // TFSBOF falls through to the first read
        case 3: // TFSLIN
            if (nextPhysicalLine())
            {
                state_ = 3;
                return true;
            }
            file_.close();
            state_ = 4;
            return true;
        case 4: // TFSEOF -> TFSDUN
            state_ = 0;
            return false;
        default:
            return false;
        }
    }

    bool TfsTextReader::matchPrefix(const char *prefix, std::string_view &suffix) const
    {
        suffix = {};
        if (!prefix || state_ != 3)
        {
            return false;
        }
        std::size_t index = 0;
        while (prefix[index] != '\0')
        {
            if (index >= line_.size())
            {
                return false;
            }
            const auto left = static_cast<unsigned char>(prefix[index]);
            const auto right = static_cast<unsigned char>(line_[index]);
            if (std::tolower(left) != std::tolower(right))
            {
                return false;
            }
            ++index;
        }
        while (index < line_.size() && line_[index] == ' ')
        {
            ++index;
        }
        if (index >= line_.size())
        {
            return false;
        }
        suffix = std::string_view(line_).substr(index);
        return true;
    }

    void TfsTextReader::abort()
    {
        if (file_.is_open())
        {
            file_.close();
        }
        textPosition_ = textLength_ = 0;
        textEof_ = false;
        line_.clear();
        state_ = 0;
    }

} // namespace wccmmud::runtime
