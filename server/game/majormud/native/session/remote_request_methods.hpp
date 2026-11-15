#pragma once

#include "active_user_methods.hpp"

#include <cstddef>

namespace wccmmud
{

    // WGServer owns the request and response transport. These callbacks expose
    // its block, parser, response, and rejection operations to the DLL logic.
    class RemoteRequestRuntime : public RemoteUserEntryRuntime, public PlayerRecords
    {
        public:
            virtual void setRequestMessageBlock() = 0;
            virtual void restoreMessageBlock() = 0;
            virtual bool standardMessageCheck(int code) = 0;
            virtual const char *convertRequestToText(char *requestBuffer) = 0;
            virtual bool samePattern(const char *text, const char *pattern) = 0;
            virtual bool sameText(const char *text, const char *expected) = 0;
            virtual int moduleMode() const = 0; // native DAT_004913f8
            virtual void setRuntimeAuxiliary(int user, long value) = 0;
            virtual void displayScanOfUsers(bool extended) = 0;
            virtual void sendReadResponse(char *requestBuffer, std::size_t recordBytes, const PlayerRecord *player,
                                          int trailingFlag) = 0;
            virtual void rejectRequest() = 0;
    };

    // Recovered name for FUN_0046e4e1. The native first argument is unused;
    // requestBuffer is its second argument and includes the vterm value at +45.
    void handle_remote_read_request(char *requestBuffer, ActiveUserListState &listState, RemoteRequestRuntime &runtime);

} // namespace wccmmud
