#include "long_text_methods.hpp"

#include <new>

namespace wccmmud
{
    namespace
    {

        constexpr auto longTextPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                        "\x1b[[\x1b[0;32m| \b \b \b \b]";

        // Native 00433724/00433752 retain the same record across parts and return it
        // to shared scratch afterward. Allocation failure is an explicit C++ failure;
        // the original LONG callers dereference the null allocation.
        struct TextBufferLease
        {
                TextBlockBufferPool &pool;
                TextBlockRecord *record;

                explicit TextBufferLease(TextBlockTable &blocks)
                    : pool(blocks.textBlockBuffers()), record(acquire_text_block_buffer(pool))
                {
                    if (!record)
                    {
                        throw std::bad_alloc();
                    }
                }

                ~TextBufferLease()
                {
                    release_text_block_buffer(record, pool);
                }
        };

        void appendPart(const TextBlockRecord &block, const char *substitution, LongTextRuntime &runtime)
        {
            const std::string_view text(block.encodedText);
            if (substitution)
            {
                runtime.appendFormattedLongText(text, substitution);
            }
            else
            {
                runtime.append(text);
            }
        }

    } // namespace

    // 0043bcca.
    std::uint32_t display_LONG_text(std::uint32_t blockNumber, const char *substitution, TextBlockTable &blocks,
                                    LongTextRuntime &runtime)
    {
        TextBufferLease buffer(blocks);
        auto &record = *buffer.record;
        record.number = blockNumber;
        record.partNumber = 0;
        runtime.configurePagination(runtime.currentUser(), 0, -19, 22, "Hit any key to continue...");
        runtime.setTerminalTextSwitch(runtime.currentUser(), 0x4f);
        blocks.selectTextBlocks();
        runtime.append(longTextPrefix);

        bool stopped = false;
        bool endedWithCarriageReturn = false;
        std::uint32_t linkTo = 0;
        for (int attempt = 0; !stopped && attempt < 100; ++attempt)
        {
            // Unlike get_text_block, LONG decodes only after a successful acquire
            // and does not overwrite the record's final byte with NUL.
            if (!blocks.seekAtOrAfter(record.number, record.partNumber, record))
            {
                stopped = true;
                continue;
            }
            decode_text_block_in_place(&record);
            if (record.number != blockNumber)
            {
                stopped = true;
                continue;
            }
            if (linkTo == 0)
            {
                linkTo = record.linkTo;
            }
            endedWithCarriageReturn = false;
            appendPart(record, substitution, runtime);
            endedWithCarriageReturn = runtime.lastOutputByte() == '\r';
            runtime.tell_user(runtime.currentUser());
            record.partNumber = static_cast<std::uint16_t>(record.partNumber + 1);
        }

        blocks.resetTextBlocks();
        if (!endedWithCarriageReturn)
        {
            runtime.append("\r");
            runtime.tell_user(runtime.currentUser());
        }
        runtime.setTerminalTextSwitch(runtime.currentUser(), 0);
        return linkTo;
    }

    // 0043be15.
    std::uint32_t display_LONG_text_to_room(std::uint32_t room, std::uint32_t map, std::uint32_t blockNumber,
                                            const char *substitution, TextBlockTable &blocks, LongTextRuntime &runtime)
    {
        TextBufferLease buffer(blocks);
        auto &record = *buffer.record;
        record.number = blockNumber;
        record.partNumber = 0;
        blocks.selectTextBlocks();
        runtime.append(longTextPrefix);

        bool stopped = false;
        bool endedWithNewline = false;
        std::uint32_t linkTo = 0;
        for (int attempt = 0; !stopped && attempt < 100; ++attempt)
        {
            if (!blocks.seekAtOrAfter(record.number, record.partNumber, record))
            {
                stopped = true;
                continue;
            }
            decode_text_block_in_place(&record);
            if (record.number != blockNumber)
            {
                stopped = true;
                continue;
            }
            if (linkTo == 0)
            {
                linkTo = record.linkTo;
            }
            endedWithNewline = false;
            appendPart(record, substitution, runtime);
            const char finalByte = runtime.lastOutputByte();
            endedWithNewline = finalByte == '\r' || finalByte == '\n';
            runtime.tell_room(map, room, -1, -1, 0, 1, endedWithNewline ? 1 : 0, 0xff);
            record.partNumber = static_cast<std::uint16_t>(record.partNumber + 1);
        }

        blocks.resetTextBlocks();
        if (!endedWithNewline)
        {
            runtime.append("\r");
            runtime.tell_room(map, room, -1, -1, 0, 1, 1, 0xff);
        }
        runtime.setTerminalTextSwitch(runtime.currentUser(), 0);
        return linkTo;
    }

} // namespace wccmmud
