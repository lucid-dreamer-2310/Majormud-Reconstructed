#include "sysop_user_report_methods.hpp"

#include <algorithm>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {

        std::string_view fieldView(const char *field, std::size_t bytes)
        {
            const auto *end = std::find(field, field + bytes, '\0');
            return {field, static_cast<std::size_t>(end - field)};
        }

        std::string leftField(std::string_view value, std::size_t width)
        {
            value = value.substr(0, std::min(value.size(), width));
            std::string result(value);
            result.append(width - value.size(), ' ');
            return result;
        }

        void appendReportRow(const PlayerRecord &player, std::string_view suffix, SysopUserReportRuntime &runtime)
        {
            std::string gameId(fieldView(player.name, 11));
            gameId.push_back(' ');
            gameId.append(fieldView(player.name + 11, 19));
            // One native prf("%-29.29s %-25.25s %s\r", userid, spr("%s %s", first, last), suffix).
            runtime.append(leftField(fieldView(player.bbsName, sizeof player.bbsName), 29) + " " +
                           leftField(gameId, 25) + " " + std::string(suffix) + "\r");
        }

    } // namespace

    // 0043cbf4.
    void display_sysop_user_report(int user, std::int32_t mode, const char *filter, SysopUserReportStore &store,
                                   SysopUserReportRuntime &runtime)
    {
        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                       "\x1b[[\x1b[0;37m| \b \b \b \b]");
        runtime.append(mode == 1 ? "Users who will not show in topten\r" : "Users of the Realm\r");
        // One prf("%-29.29s %-25.25s\r", "Userid", "GameID").
        runtime.append(leftField("Userid", 29) + " " + leftField("GameID", 25) + "\r");
        runtime.tell_user(user);
        runtime.clrprf();

        auto &state = runtime.reportState(user);
        state.modeAt04 = mode;
        state.fieldAt08 = 0;
        state.flagsAt00 |= 0x08U;
        state.absolutePositionAt14 = 0;
        if (filter)
        {
            // Native strncpy pads a short filter through byte +0x2a.
            std::fill_n(state.filterAt18.data(), 19, '\0');
            const auto count = std::min<std::size_t>(19, std::strlen(filter));
            std::memcpy(state.filterAt18.data(), filter, count);
        }
        else
        {
            // Native strcpy("\0") only clears the first shared byte. Bytes 1..18
            // retain the prior +0x18 session contents; +0x2b is cleared below.
            state.filterAt18[0] = '\0';
        }
        state.filterAt18[19] = '\0';

        // The DLL writes the substate through _usrptr, the current user; callers report on the current user.
        runtime.setHostSubstate(user, 0x87);
        runtime.displayNextReportedUser(user, store);
    }

    void SysopUserReportRuntime::displayNextReportedUser(int user, SysopUserReportStore &store)
    {
        display_next_reported_user(user, store, *this);
    }

    // 0043cd0a. One invocation advances at most one Btrieve record; filtered-out
    // records are deliberately not skipped in an inner loop.
    void display_next_reported_user(int user, SysopUserReportStore &store, SysopUserReportRuntime &runtime)
    {
        auto &state = runtime.reportState(user);
        PlayerRecord player{};
        std::uint32_t absolute = 0;
        const bool found = state.absolutePositionAt14 == 0
                               ? store.firstByReportKey(player, absolute)
                               : store.nextAfterAbsolute(state.absolutePositionAt14, player, absolute);

        if (found)
        {
            state.absolutePositionAt14 = absolute;
            if (state.modeAt04 == 1)
            {
                if ((player.flagsAt700 & 0x4000U) != 0 || player.editedAt6FC != 0)
                {
                    appendReportRow(player, player.editedAt6FC != 0 ? "(Editted)" : "", runtime);
                    runtime.tell_user(user);
                }
            }
            else
            {
                const auto filter = fieldView(state.filterAt18.data(), state.filterAt18.size());
                const bool matches = filter.empty() || runtime.sameIn(filter, fieldView(player.bbsName, 30)) ||
                                     runtime.sameIn(filter, fieldView(player.name, 11)) ||
                                     runtime.sameIn(filter, fieldView(player.name + 11, 19));
                if (matches)
                {
                    appendReportRow(player, fieldView(player.gangNameAt6C8, 20), runtime);
                    runtime.tell_user(user);
                }
            }
        }
        else
        {
            state.flagsAt00 &= ~0x08U;
            runtime.setHostSubstate(user, 0x82);
            runtime.prfPrompt(user);
            runtime.tell_user(user);
        }
    }

} // namespace wccmmud
