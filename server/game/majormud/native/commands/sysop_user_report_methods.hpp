#pragma once

#include "command_methods.hpp"
#include "game_records.hpp"
#include "native_scalar.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    struct SysopUserReportState
    {
            NativeScalar<std::int32_t> modeAt04 = 0;
            NativeScalar<std::int32_t> fieldAt08 = 0;
            NativeScalar<std::uint32_t> flagsAt00 = 0;
            NativeScalar<std::uint32_t> absolutePositionAt14 = 0;
            NativeArray<char, 20> filterAt18;
    };

    class SysopUserReportStore
    {
        public:
            virtual ~SysopUserReportStore() = default;
            // These adapters contain the native key-2 operation 0x0c and the
            // acquire-absolute/query-next/relock sequence respectively.
            virtual bool firstByReportKey(PlayerRecord &record, std::uint32_t &absolutePosition) = 0;
            virtual bool nextAfterAbsolute(std::uint32_t previousAbsolute, PlayerRecord &record,
                                           std::uint32_t &absolutePosition) = 0;
    };

    class SysopUserReportRuntime : public BufferedGameOutput
    {
        public:
            virtual SysopUserReportState &reportState(int user) = 0;
            virtual void setHostSubstate(int user, std::int32_t substate) = 0;
            virtual void prfPrompt(int user) = 0;
            virtual bool sameIn(std::string_view query, std::string_view value) = 0;
            // 0043cd0a, reached from display_sysop_user_report; the default runs display_next_reported_user.
            virtual void displayNextReportedUser(int user, SysopUserReportStore &store);
    };

    void display_sysop_user_report(int user, std::int32_t mode, const char *filter, SysopUserReportStore &store,
                                   SysopUserReportRuntime &runtime);
    void display_next_reported_user(int user, SysopUserReportStore &store, SysopUserReportRuntime &runtime);

} // namespace wccmmud
