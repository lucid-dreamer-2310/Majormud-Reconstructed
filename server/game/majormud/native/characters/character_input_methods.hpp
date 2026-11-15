#pragma once

#include "runtime_helpers.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    struct CharacterInputEntry
    {
            std::uint32_t flags = 0;          // native per-user +0
            std::int32_t length = 0;          // +0x4c
            FixedBuffer256 *buffer = nullptr; // +0x50
            std::uint8_t escapeState = 0;     // +0x95
    };

    class CharacterInputRuntime
    {
        public:
            virtual ~CharacterInputRuntime() = default;
            virtual int currentUser() const = 0;
            virtual CharacterInputEntry &inputEntry(int user) = 0;
            virtual int bytesWaiting(int user) = 0;
            virtual std::uint8_t readByte(int user) = 0;

            // btuica(user, &stackByte, 1) may return without writing. Its return is
            // ignored by the DLL, so preserve the destination across such a read.
            virtual void readByteInto(int user, std::uint8_t &stackByte)
            {
                stackByte = readByte(user);
            }

            // The physical first-read stack value is undefined by the DLL body.
            // A controlled original oracle can supply its seeded local byte here.
            virtual std::uint8_t initialReadLocalByte() const
            {
                return 0;
            }

            virtual void transmit(int user, std::string_view bytes) = 0;
            virtual void clearPrintBuffer() = 0;
            virtual void setHostInput(const char *line) = 0;
            virtual void parseHostInput() = 0;
            virtual void dispatchGameInput() = 0;
    };

    void handle_CHAR_input(int user, FixedBufferPool256 &pool, CharacterInputRuntime &runtime);

} // namespace wccmmud
