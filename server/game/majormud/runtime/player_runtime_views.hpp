#pragma once

#include "session_entry_methods.hpp"
#include "fullscreen_host_methods.hpp"
#include "sysop_command_methods.hpp"
#include "topten_methods.hpp"
#include "user_polling_methods.hpp"
#include "gang_methods.hpp"
#include "sysop_user_report_methods.hpp"
#include "create_player_methods.hpp"

namespace wccmmud::runtime
{

    // These methods address the same 00479104 + user*0xc0 entry. Bind its
    // overlapping DWORDs immediately, including across nested native calls.
    // Owning/copying a PlayerCommandState must never retain another user's bindings.
    struct PlayerRuntimeViews
    {
            PlayerCreationScratch creation{};
            SessionEntryScratch scratch;
            SysopCommandScratch sysopScratch;
            TopTenReportState topTen;
            UserPollingEntry pollingEntry;
            GangMemberReportState gangMemberReport;
            SysopUserReportState sysopUserReport;
            FullscreenHostUserState fullscreen;

            PlayerRuntimeViews()
            {
                bind();
            }

            PlayerRuntimeViews(const PlayerRuntimeViews &other) noexcept
                : creation(other.creation), scratch(other.scratch), sysopScratch(other.sysopScratch),
                  topTen(other.topTen), pollingEntry(other.pollingEntry), gangMemberReport(other.gangMemberReport),
                  sysopUserReport(other.sysopUserReport), fullscreen(other.fullscreen), valueAt14_(other.valueAt14_),
                  cursorAt54_(other.cursorAt54_)
            {
                bind();
            }

            PlayerRuntimeViews &operator=(const PlayerRuntimeViews &other) noexcept
            {
                if (this != &other)
                {
                    creation = other.creation;
                    scratch = other.scratch;
                    sysopScratch = other.sysopScratch;
                    topTen = other.topTen;
                    pollingEntry = other.pollingEntry;
                    gangMemberReport = other.gangMemberReport;
                    sysopUserReport = other.sysopUserReport;
                    fullscreen = other.fullscreen;
                }
                return *this;
            }

        private:
            void bind()
            {
                auto &flags_ = creation.valueAt00;
                auto &position_ = reinterpret_cast<std::int32_t &>(creation.valueAt04);
                auto &target_ = reinterpret_cast<std::int32_t &>(creation.valueAt08);
                scratch.flagsAt00.bind(flags_);
                sysopScratch.flagsAt00.bind(flags_);
                topTen.flagsAt00.bind(flags_);
                pollingEntry.flags.bind(flags_);
                gangMemberReport.flagsAt00.bind(flags_);
                sysopUserReport.flagsAt00.bind(flags_);
                fullscreen.flagsAt00.bind(flags_);
                fullscreen.fieldAt54.bind(cursorAt54_);
                scratch.inputPositionAt54.bind(cursorAt54_);
                sysopScratch.reportPositionAt04.bind(position_);
                topTen.limitAt04.bind(position_);
                pollingEntry.stage.bind(position_);
                gangMemberReport.expectedMembersAt04.bind(position_);
                sysopUserReport.modeAt04.bind(position_);
                sysopScratch.reportTargetAt08.bind(target_);
                topTen.indexAt08.bind(target_);
                pollingEntry.target.bind(target_);
                gangMemberReport.displayedMembersAt08.bind(target_);
                sysopUserReport.fieldAt08.bind(target_);
                // Signed and corresponding unsigned DWORD views are permitted aliases.
                scratch.addonNumberAt14.bind(valueAt14_);
                topTen.valueAt14.bind(reinterpret_cast<std::uint32_t &>(valueAt14_));
                gangMemberReport.absolutePositionAt14.bind(reinterpret_cast<std::uint32_t &>(valueAt14_));
                sysopUserReport.absolutePositionAt14.bind(reinterpret_cast<std::uint32_t &>(valueAt14_));
                sysopUserReport.filterAt18.bind(gangMemberReport.gangNameAt18);
            }

            std::uint32_t cursorAt54_ = 0;
            std::int32_t valueAt14_ = 0;
    };

} // namespace wccmmud::runtime
