#pragma once

#include "game_methods.hpp"
#include "record_caches.hpp"

#include <string_view>

namespace wccmmud
{

    struct PreparedGameModuleText
    {
            std::string_view payload;
            std::size_t sourceLength = 0;
    };

    struct GameModuleTextPacket
    {
            std::string_view systemId;
            std::string_view moduleName; // "WCCMMUD"
            std::uint8_t packetType;     // 3
            std::string_view accountName;
            std::string_view textField; // "gentext"
            std::string_view payload;   // c2bcpy output
            std::uint16_t frameLength;  // senddpk's USHORT length, not its stack DWORD
    };

    class TellUserRuntime : public PlayerRecords, public GameSessions
    {
        public:
            virtual std::string_view formattedBuffer() const = 0;
            virtual void rewindFormattedBuffer() = 0;

            // GALGSBL transport calls used by the native tell_user body.
            virtual void sendWholeBbsMessage(int user, std::string_view text) = 0; // btuxmt
            virtual void sendBbsBytes(int user, std::string_view bytes) = 0;       // btuxct

            // Per-terminal runtime record at DAT_00479104 + user*0xc0 + 0x54.
            virtual std::int32_t cursorAdjustment(int user) const = 0;
            virtual void setCursorAdjustment(int user, std::int32_t value) = 0;

            // The 0x80 path calls these host helpers before senddpk. Preparation maps
            // stp4cs, cleanup_data_for_cs and c2bcpy; packet sending maps senddpk.
            // Preparation edits the formatted buffer in place even when no send follows;
            // modes 3/4 transmit that cleaned buffer through the VT service.
            // sourceLength is the cleaned C-string length. Borrowed system/account
            // views and prepared payload must remain alive and unchanged through
            // packet delivery. VT deliberately reloads formattedBuffer after routing.
            virtual PreparedGameModuleText prepareGameModuleText(std::string_view text) = 0;
            virtual std::string_view systemId() const = 0;
            virtual std::string_view accountName(int user) const = 0;
            virtual void sendGameModulePacket(int user, const GameModuleTextPacket &packet) = 0;
            virtual std::uint8_t connectionMode(int user) const = 0;
            virtual int virtualTerminalMode() const = 0;
            virtual bool vtmsndok(int user) const = 0;
            virtual int socketForUser(int user) const = 0;
            virtual void sendVirtualTerminal(int socket, std::string_view text) = 0;
    };

    // 0046b170: delivers the current prf buffer and rewinds prfptr to prfbuf.
    std::uint32_t tell_user(int user, TellUserRuntime &runtime);

} // namespace wccmmud
