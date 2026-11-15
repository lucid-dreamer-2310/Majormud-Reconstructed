#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace wccmmud
{

    struct UserCleanupScanState
    {
            std::string currentAccount;           // native DAT_0048be40
            bool deletionPending = false;         // DAT_0048be64
            bool deletionConfirmed = false;       // DAT_00499bd0
            bool suppressWaitCycle = false;       // DAT_0048be18
            std::uint32_t minimumLifeMinutes = 0; // DAT_0048be1c
            int maximumInactiveDays = 0;          // DAT_0048be20
            std::uint32_t minimumExperience = 0;  // DAT_0048be24
            bool itemRemovalPending = false;      // DAT_0048be65
            bool itemRemovalConfirmed = false;    // DAT_00499bd1
    };

    struct XrefAccountView
    {
            std::string lastLoginDate;
            int daysSinceLastLogin = 0;
            // Original prf receives account-record +0x100 first, +0xF0 second.
            // Ghidra omitted these pushes; the IDA instruction sequence supplies both.
            std::string bbsClass;
            std::string bbsSubClass;
    };

    class UserCleanupScanRuntime : public BufferedGameOutput
    {
        public:
            virtual int hostSubstate(int user) const = 0;
            virtual void setHostSubstate(int user, int value) = 0;
            virtual void prfWaitCycle() = 0;
            virtual void stopPolling(int user) = 0;
            virtual void deleteOfflineUser(std::string_view account) = 0;
            virtual void selectPlayerBlock() = 0;
            virtual void selectAccountBlock() = 0;
            virtual void restoreBlock() = 0;
            // Operation 8: advance scan after the current account key.
            virtual const PlayerRecord *nextPlayer(std::string_view accountKey) = 0;
            // Operation 5: account lookup by the scanned player's BBS name.
            virtual bool accountFor(std::string_view account, XrefAccountView &view) = 0;
            virtual int daysSince(std::uint16_t packedDate) = 0;
            virtual std::string dateText(std::uint16_t packedDate) = 0;
    };

    // 0045f7d3. One polling invocation processes at most one candidate.
    void xref_users_polling_routine(UserCleanupScanState &state, UserCleanupScanRuntime &runtime);

} // namespace wccmmud
