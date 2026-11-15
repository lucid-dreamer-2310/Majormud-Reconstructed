#include "recovery_remote_methods.hpp"

#include <algorithm>
#include <cstring>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        template <std::size_t Size> void copyToBasicField(std::array<char, Size> &destination, std::string_view source)
        {
            destination.fill(' ');
            const auto count = std::min(destination.size(), source.size());
            std::copy_n(source.begin(), count, destination.begin());
        }

    } // namespace

    // 0046bc13. get_room_data receives room first and map second in the DLL.
    void schedule_room_recovery(std::uint32_t roomNumber, std::uint32_t mapNumber, bool wholeArea, RoomRecords &rooms,
                                RecoveryState &state, BufferedGameOutput &output)
    {
        auto *room = rooms.get_room_data(roomNumber, mapNumber);
        if (!room)
        {
            return;
        }

        if (!wholeArea)
        {
            room->regenerationCountAt606 = 0;
            room->dirty = 1;
            output.append("Room reset - monsters will start generating appropriately.\r");
        }
        else if (room->areaRecoveryRoomAt5C4 != 0)
        {
            if (auto *controller = rooms.get_room_data(room->areaRecoveryRoomAt5C4, mapNumber))
            {
                controller->areaRecoveryStateAt5C0 = 0;
                controller->dirty = 1;
                output.append("Area Reset - monsters will start generating appropriately.\r");
            }
        }

        output.append("Recovery will be done during next shutdown period.\r");
        state.required = true;
        output.tell_user(output.currentUser());
    }

    // 0046e498. c2bcpy converts C strings into space-padded fixed Basic fields.
    const MissingRemoteMudUser &missing_remote_mud_user()
    {
        static MissingRemoteMudUser missing;
        missing = {};
        missing.status = 1;
        copyToBasicField(missing.name, "<none>");
        copyToBasicField(missing.description, "<none>");
        return missing;
    }

    // 0046bdf6. End-of-file failure deliberately leaves the TFS file active; the
    // DLL calls tfsabt only after a matching state-three record is decoded.
    bool lookup_dma_registration_record(const char *prefix, std::array<char, 9> &recordKey,
                                        std::array<char, 52> &expectedToken, DmaLookupRuntime &runtime)
    {
        if (!prefix)
        {
            return false;
        }
        recordKey[0] = '\0';
        expectedToken[0] = '\0';
        if (!runtime.openDmaTextFile("WCCDMA.SYS"))
        {
            return false;
        }

        while (runtime.readDmaTextLine())
        {
            if (runtime.dmaTextState() != 3 || !runtime.matchDmaTextPrefix(prefix))
            {
                continue;
            }

            auto *line = runtime.mutableDmaTextLine();
            auto *afterFirstWord = const_cast<char *>(runtime.skpwrd(line));
            if (*afterFirstWord != '\0')
            {
                *afterFirstWord = '\0';
                const auto *remainder = runtime.skpwht(afterFirstWord + 1);
                std::strncpy(expectedToken.data(), remainder, 50);
                expectedToken[49] = '\0';
                runtime.removeWhitespace(expectedToken.data());
            }
            runtime.removeWhitespace(line);
            std::strncpy(recordKey.data(), line, 8);
            recordKey[8] = '\0';
            runtime.abortDmaTextFile();
            return true;
        }
        return false;
    }

    // 0046bec7. Diagnostics remain buffered exactly as in the native routine; it
    // restores the prior current user without flushing either failure message.
    bool validate_remote_dma_registration(int user, const char *turnNumber, RegistrationEncodingState &encoding,
                                          RemoteRegistrationRuntime &runtime)
    {
        const int previousUser = runtime.currentUser();
        if (!runtime.hasChannel(user))
        {
            return true;
        }

        runtime.curusr(user);
        const auto *tcpIp = runtime.currentTcpIp();
        if (!tcpIp)
        {
            runtime.append("Failed first check");
            runtime.curusr(previousUser);
            return false;
        }

        std::array<char, 9> recordKey{};
        std::array<char, 52> expectedToken{};
        if (!lookup_dma_registration_record(tcpIp, recordKey, expectedToken, runtime))
        {
            runtime.append("Failed lookup ip ");
            runtime.append(tcpIp);
            runtime.append(", ");
            runtime.append(recordKey.data());
            runtime.append(", ");
            runtime.append(expectedToken.data());
            runtime.append("\r");
            runtime.curusr(previousUser);
            return false;
        }

        // TODO: fix only after compatibility validation: the native builder is
        // passed turnNumber but ignores it, weakening the apparent check.
        (void)turnNumber;
        const auto generated = build_paired_registration_token(tcpIp, recordKey.data(), encoding);
        const bool matches = generated == std::string_view(expectedToken.data());
        runtime.curusr(previousUser);
        return matches;
    }

} // namespace wccmmud
