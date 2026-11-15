#include "character_input_methods.hpp"

#include <cstring>

namespace wccmmud
{

    // 004088ec. WGSERVER owns the byte stream; the module retains one 256-byte
    // line buffer and an ANSI escape state for each active terminal.
    void handle_CHAR_input(int user, FixedBufferPool256 &pool, CharacterInputRuntime &runtime)
    {
        auto &input = runtime.inputEntry(user);
        if (!input.buffer)
        {
            input.buffer = acquire_fixed_buffer_256(pool);
            if (!input.buffer)
            {
                runtime.inputEntry(runtime.currentUser()).flags &= ~0x10u;
                return;
            }
            input.length = 0;
            (*input.buffer)[0] = 0;
        }
        auto *buffer = input.buffer;
        if (!buffer)
        {
            runtime.inputEntry(runtime.currentUser()).flags &= ~0x10u;
            return;
        }
        std::int32_t length = input.length;
        std::uint8_t byte = runtime.initialReadLocalByte();

        while (runtime.bytesWaiting(user) > 0)
        {
            runtime.readByteInto(user, byte);
            if (input.escapeState == 2)
            {
                input.escapeState = 0;
                continue;
            }
            if (input.escapeState == 1 && byte == '[')
            {
                input.escapeState = 2;
                continue;
            }

            if (byte == 0x1b)
            {
                input.escapeState = 1;
                continue;
            }
            if (byte == 0x08 || byte == 0x09)
            {
                if (length > 0)
                {
                    const char echo = static_cast<char>(byte);
                    runtime.transmit(user, std::string_view(&echo, 1));
                    (*buffer)[length] = 0;
                    --length;
                }
                continue;
            }
            if (byte == 0x0a || byte == 0x0d)
            {
                runtime.transmit(user, std::string_view("\n\r", 2));
                runtime.clearPrintBuffer();
                (*buffer)[length] = 0;
                runtime.setHostInput(reinterpret_cast<const char *>(buffer->data()));
                input.length = 0;
                (*buffer)[0] = 0;
                runtime.parseHostInput();
                runtime.dispatchGameInput();
                return;
            }
            if (byte == 0x15)
            {
                // 00408AB9 tests ESI for zero, not signed positivity. A malformed
                // negative length therefore emits backspaces through wraparound.
                while (length != 0)
                {
                    runtime.transmit(user, std::string_view("\b", 1));
                    auto bits = static_cast<std::uint32_t>(length) - 1u;
                    std::memcpy(&length, &bits, sizeof length);
                }
                (*buffer)[0] = 0;
                continue;
            }
            if ((byte >= 1 && byte <= 7) || byte == 0x0b || byte == 0x0c || (byte >= 0x0e && byte <= 0x14) ||
                (byte >= 0x16 && byte <= 0x1a) || byte >= 0x80)
            {
                runtime.transmit(user, std::string_view("\a", 1));
                continue;
            }
            if (length >= 0xfd)
            {
                runtime.transmit(user, std::string_view("\a", 1));
                continue;
            }
            const char echo = static_cast<char>(byte);
            runtime.transmit(user, std::string_view(&echo, 1));
            (*buffer)[length++] = byte;
            (*buffer)[length] = 0;
        }
        input.length = length;
    }

} // namespace wccmmud
