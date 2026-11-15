#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"
#include "registration_encoding_methods.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace wccmmud
{

    struct RecoveryState
    {
            std::uint8_t &required; // DLL byte 00482135, shared before tell_user
    };

    // Recovered semantic name for FUN_0046bc13.
    void schedule_room_recovery(std::uint32_t roomNumber, std::uint32_t mapNumber, bool wholeArea, RoomRecords &rooms,
                                RecoveryState &state, BufferedGameOutput &output);

#pragma pack(push, 1)

    struct MissingRemoteMudUser
    {
            std::uint32_t status;
            std::array<char, 29> name;
            std::array<char, 40> description;
            std::array<std::uint8_t, 3> trailing;
    };

#pragma pack(pop)

    static_assert(sizeof(MissingRemoteMudUser) == 0x4c);
    static_assert(offsetof(MissingRemoteMudUser, name) == 4);
    static_assert(offsetof(MissingRemoteMudUser, description) == 0x21);

    // Recovered semantic name for FUN_0046e498.
    const MissingRemoteMudUser &missing_remote_mud_user();

    class DmaLookupRuntime : public TextPrimitives
    {
        public:
            virtual bool openDmaTextFile(const char *fileName) = 0;
            virtual bool readDmaTextLine() = 0;
            virtual int dmaTextState() const = 0;
            // WG tfspfx advances shared tfspst past prefix and whitespace on a match.
            // A matching line with no remaining text returns false.
            virtual bool matchDmaTextPrefix(const char *prefix) = 0;
            // Returns that current tfspst suffix, not the original beginning of line.
            virtual char *mutableDmaTextLine() = 0;
            virtual void removeWhitespace(char *text) = 0;
            virtual void abortDmaTextFile() = 0;
    };

    // Recovered semantic name for FUN_0046bdf6. The first output is eight bytes
    // plus a terminator; the expected-token buffer preserves the native 52-byte
    // caller allocation and forced terminator at byte 49.
    bool lookup_dma_registration_record(const char *prefix, std::array<char, 9> &recordKey,
                                        std::array<char, 52> &expectedToken, DmaLookupRuntime &runtime);

    class RemoteRegistrationRuntime : public BufferedGameOutput, public DmaLookupRuntime
    {
        public:
            virtual bool hasChannel(int user) const = 0;
            virtual void curusr(int user) = 0;
            // Null represents either a missing TCP_IP text variable or a null callback.
            virtual const char *currentTcpIp() = 0;
    };

    // Recovered semantic name for FUN_0046bec7. turnNumber is passed to the native
    // token builder but that builder never reads its first argument.
    bool validate_remote_dma_registration(int user, const char *turnNumber, RegistrationEncodingState &encoding,
                                          RemoteRegistrationRuntime &runtime);

} // namespace wccmmud
