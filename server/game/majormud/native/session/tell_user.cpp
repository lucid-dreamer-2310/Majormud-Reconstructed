#include "tell_user.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace wccmmud
{
    namespace
    {
        constexpr std::string_view beginScreen = "\x1b[s\x1b[1;21r\x1b[21;1f\x1b[K";
        constexpr std::string_view beginScreenWithoutClear = "\x1b[s\x1b[1;21r\x1b[21;1f";
        constexpr std::string_view restoreScreen = "\x1b[22;24r\x1b[u\x1b[0;37;40m";
        constexpr std::string_view restoreScreenWithoutColor = "\x1b[22;24r\x1b[u";

        bool isAsciiLetter(unsigned char value)
        {
            return (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z');
        }

        void sendCursorRight(int user, TellUserRuntime &runtime)
        {
            const auto adjustment = runtime.cursorAdjustment(user);
            if (adjustment <= 0)
            {
                return;
            }
            // TODO: fix the native local_14[10] + sprintf path: cursor offsets above
            // six decimal digits overrun that stack buffer. Keep this port bounded.
            char sequence[32]{};
            const auto length = std::snprintf(sequence, sizeof sequence, "\x1b[%dC", adjustment);
            if (length > 0)
            {
                runtime.sendBbsBytes(user, std::string_view(sequence, static_cast<std::size_t>(length)));
            }
        }

        void beginFormattedOutput(int user, TellUserRuntime &runtime)
        {
            runtime.sendBbsBytes(user, runtime.cursorAdjustment(user) == 0 ? beginScreen : beginScreenWithoutClear);
        }
    } // namespace

    std::uint32_t tell_user(int user, TellUserRuntime &runtime)
    {
        const auto host = runtime.usroff(user);

        if ((host.flagsAt02 & 0x80u) != 0)
        {
            // 0046b18c..0046b24b prepares and mutates prfbuf for EVERY remote
            // connection mode, including modes that ultimately send nothing.
            const auto system = runtime.systemId();
            const auto prepared = runtime.prepareGameModuleText(runtime.formattedBuffer());
            const auto account = runtime.accountName(user);
            const auto mode = runtime.connectionMode(user);
            if (mode < 3)
            {
                const GameModuleTextPacket packet{system,
                                                  "WCCMMUD",
                                                  3,
                                                  account,
                                                  "gentext",
                                                  prepared.payload,
                                                  static_cast<std::uint16_t>(prepared.sourceLength + 0x1fu)};
                runtime.sendGameModulePacket(user, packet);
            }
            else if (mode < 5 && runtime.virtualTerminalMode() == 2 && runtime.vtmsndok(user))
            {
                runtime.sendVirtualTerminal(runtime.socketForUser(user), runtime.formattedBuffer());
            }
            runtime.rewindFormattedBuffer();
            return 0;
        }

        const auto *player = runtime.get_player(user);
        if (!player || (player->flagsAt7D4 & 0x10u) == 0 || !is_active_game_user(user, runtime))
        {
            runtime.sendWholeBbsMessage(user, runtime.formattedBuffer());
            runtime.rewindFormattedBuffer();
            return 0;
        }

        // Native strlen follows the player/active-session lookups. The scratch
        // write index rewinds at a newline or cursor escape without erasing bytes.
        // A later ANSI rollback can expose those retained bytes (0046b416).
        const auto source = runtime.formattedBuffer();
        std::vector<char> translated;
        translated.reserve(source.size());
        std::size_t outputSize = 0;
        const auto put = [&](char byte)
        {
            if (outputSize == translated.size())
            {
                translated.push_back(byte);
            }
            else
            {
                translated[outputSize] = byte;
            }
            ++outputSize;
        };
        std::size_t input = 0;
        std::uint8_t visibleColumns = 0;
        std::uint8_t ansiStart = 0;
        bool inAnsiSequence = false;
        bool stripPipeSegment = false;
        bool startedTerminalOutput = false;

        while (input < source.size())
        {
            const auto byte = static_cast<unsigned char>(source[input]);
            if (stripPipeSegment && byte == '|')
            {
                while (input < source.size() && source[input] != ']')
                {
                    ++input;
                }
                stripPipeSegment = false;
                if (input < source.size())
                {
                    ++input;
                }
                continue;
            }

            put(static_cast<char>(byte));
            std::uint8_t nextVisibleColumns = visibleColumns;
            if (inAnsiSequence)
            {
                nextVisibleColumns = static_cast<std::uint8_t>(nextVisibleColumns + 1u);
                if (isAsciiLetter(byte))
                {
                    inAnsiSequence = false;
                    if (byte == 'D' || byte == 'K')
                    {
                        const auto cursor = runtime.cursorAdjustment(user);
                        const auto sequenceLength = static_cast<std::uint8_t>(outputSize - ansiStart);
                        nextVisibleColumns = static_cast<std::uint8_t>(nextVisibleColumns - sequenceLength);
                        outputSize = ansiStart;
                        if (cursor != 0)
                        {
                            runtime.setCursorAdjustment(user, 0);
                        }
                    }
                }
            }

            if (byte == 0x1b)
            {
                inAnsiSequence = true;
                ansiStart = static_cast<std::uint8_t>(outputSize - 1u);
                nextVisibleColumns = static_cast<std::uint8_t>(nextVisibleColumns + 1u);
                if (input + 4u < source.size())
                {
                    if (source[input + 1u] == '[' && source[input + 2u] == '[')
                    {
                        put(source[input + 2u]);
                        nextVisibleColumns = static_cast<std::uint8_t>(nextVisibleColumns + 1u);
                        stripPipeSegment = true;
                        input += 4u;
                    }
                    else
                    {
                        put(source[input + 1u]);
                        nextVisibleColumns = static_cast<std::uint8_t>(nextVisibleColumns + 1u);
                        ++input;
                    }
                }
            }
            else if (byte == '\b')
            {
                if (outputSize > 2u)
                {
                    outputSize -= 2u;
                }
            }
            else if (byte == '\r' || byte == '\n')
            {
                // The DLL keeps the source newline and appends its opposite, so
                // either CR or LF becomes a two-byte line ending on the wire.
                put(byte == '\n' ? '\r' : '\n');
                put('\0');
                --outputSize; // 0046b55f stores NUL beyond the exact-count slice.
                if (!startedTerminalOutput)
                {
                    beginFormattedOutput(user, runtime);
                    startedTerminalOutput = true;
                }
                sendCursorRight(user, runtime);
                runtime.sendBbsBytes(user, std::string_view(translated.data(), outputSize));
                runtime.setCursorAdjustment(user, 0);
                outputSize = 0;
                nextVisibleColumns = 0;
            }

            visibleColumns = nextVisibleColumns;
            ++input;
        }

        if (outputSize != 0)
        {
            if (!startedTerminalOutput)
            {
                beginFormattedOutput(user, runtime);
                startedTerminalOutput = true;
            }
            sendCursorRight(user, runtime);

            // 0046b6ed tests the final written byte at scratch + outputSize - 1.
            if (translated[outputSize - 1] == '\x01')
            {
                --outputSize;
                runtime.sendBbsBytes(user, std::string_view(translated.data(), outputSize));
                runtime.setCursorAdjustment(user, 0);
            }
            else
            {
                runtime.sendBbsBytes(user, std::string_view(translated.data(), outputSize));
                runtime.setCursorAdjustment(user, runtime.cursorAdjustment(user) +
                                                      static_cast<std::int32_t>(outputSize) - visibleColumns);
            }
        }

        if (startedTerminalOutput)
        {
            runtime.sendBbsBytes(user, runtime.cursorAdjustment(user) == 0 ? restoreScreen : restoreScreenWithoutColor);
        }
        runtime.rewindFormattedBuffer();
        return 0;
    }

} // namespace wccmmud
