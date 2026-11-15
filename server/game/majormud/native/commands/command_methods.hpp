#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace wccmmud
{

    // Semantic nodes, not overlays: DLL nodes contain 256 text bytes and a 32-bit
    // next pointer at +0x100. Native pointers and ownership may be wider here.
    struct PendingCommand
    {
            char text[256]{};
            PendingCommand *next = nullptr;
    };

    struct PendingCommands
    {
            explicit PendingCommands(std::size_t users) : heads(users, nullptr)
            {
            }

            std::vector<PendingCommand *> heads; // runtime +0x9c in each 0xc0-byte entry
            PendingCommand *freeList = nullptr;  // DLL 00488660
            std::vector<std::unique_ptr<PendingCommand[]>> allocations;
    };

    // Recovered names for FUN_00450d82 / FUN_00450e0a; not original export names.
    PendingCommand *allocate_pending_command(PendingCommands &state);
    void recycle_pending_command(PendingCommand *command, PendingCommands &state);
    bool commands_pending(int user, const PendingCommands &state);
    void cleanup_pending_commands(int user, PendingCommands &state);

    class BufferedGameOutput
    {
        public:
            virtual ~BufferedGameOutput() = default;
            virtual int currentUser() const = 0;
            // Append literal bytes to prf's shared output buffer (not a format string).
            virtual void append(std::string_view text) = 0;

            // Native prf("%s\r", text) boundary. The pointer is intentionally passed
            // before any host rendering so controlled adapters can retain null/invalid
            // pointer identity. Ordinary host adapters render null as an empty string;
            // production callers of this boundary supply valid NUL-terminated buffers.
            virtual void appendStringCarriageReturn(const char *text)
            {
                std::string line(text ? text : "");
                line += '\r';
                append(line);
            }

            // Native prf("%s ", text) boundary for room and shop descriptions.
            virtual void appendStringSpace(const char *text)
            {
                std::string field(text ? text : "");
                field += ' ';
                append(field);
            }

            virtual void tell_user(int user) = 0;
            virtual void clrprf() = 0;

            // Host file location for native relative game-file opens such as MAP.
            virtual std::string gameFilePath(std::string_view name) const
            {
                return std::string(name);
            }
    };

    class PendingCommandRuntime : public BufferedGameOutput
    {
        public:
            virtual void rstrin() = 0;
            // Exposes the shared BBS input as a valid NUL-terminated string.
            virtual const char *input() const = 0;
            virtual void setInput(const char *text) = 0;
            virtual void curusr(int user) = 0;
            virtual bool diagnosticsEnabled(int user) const = 0; // runtime 0x14 entry +0
            virtual void parsin() = 0;
            virtual void execute_input(bool pending) = 0;
            virtual void echonu(int user) = 0;
    };

    void add_delayed_command(PendingCommands &state, PendingCommandRuntime &runtime);
    void execute_pending_command(int user, PendingCommands &state, PendingCommandRuntime &runtime);

    struct MultipleOptions
    {
            std::uint32_t count = 0; // DLL 0048ecac, wrapping increment
    };

    void reset_multiple_options(MultipleOptions &state);
    std::int32_t add_multiple_option(const char *option, MultipleOptions &state, BufferedGameOutput &output);
    std::uint8_t terminate_multiple_matches(std::uint8_t discard, MultipleOptions &state, BufferedGameOutput &output);

    struct SpellToldFlags
    {
            std::uint8_t at485964 = 0;
            std::uint8_t at485965 = 0;
    };

    void clear_spell_told_flags(SpellToldFlags &state);

} // namespace wccmmud
