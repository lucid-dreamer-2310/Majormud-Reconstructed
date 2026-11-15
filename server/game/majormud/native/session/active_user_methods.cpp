#include "active_user_methods.hpp"
#include "support_methods.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace wccmmud
{
    namespace
    {

        std::string bounded(const char *text, std::size_t maximum)
        {
            const auto *end = std::find(text, text + maximum, '\0');
            return {text, static_cast<std::size_t>(end - text)};
        }

        std::string upperName(const PlayerRecord &player)
        {
            auto name = bounded(player.name, 11);
            std::transform(name.begin(), name.end(), name.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
            return name;
        }

    } // namespace

    // 0046ba91. Native temporary strings are uppercase eleven-byte allocations;
    // equal names consume the first still-unassigned terminal in terminal order.
    void assign_active_user_sort_positions(PlayerRecords &players, ActiveUserListState &state)
    {
        std::vector<std::string> names;
        names.reserve(state.sortedPositions.size());
        for (std::size_t user = 0; user < state.sortedPositions.size(); ++user)
        {
            if (state.sortedPositions[user] == -1)
            {
                continue;
            }
            const auto *player = players.get_player(static_cast<int>(user));
            if (player)
            {
                names.push_back(upperName(*player));
            }
        }
        std::sort(names.begin(), names.end());

        for (std::size_t position = 0; position < names.size(); ++position)
        {
            for (std::size_t user = 0; user < state.sortedPositions.size(); ++user)
            {
                if (state.sortedPositions[user] != -2)
                {
                    continue;
                }
                const auto *player = players.get_player(static_cast<int>(user));
                if (!player || upperName(*player) != names[position])
                {
                    continue;
                }
                state.sortedPositions[user] = static_cast<std::int32_t>(position);
                break;
            }
        }
    }

    // 0046b9f7. Width includes the separating space and is clamped to the native
    // maximum of 29 columns.
    void rebuild_active_user_order(GameSessions &sessions, PlayerRecords &players, ActiveUserListState &state)
    {
        const auto terminalCount = std::max(sessions.terminalCount(), 0);
        state.sortedPositions.assign(static_cast<std::size_t>(terminalCount), -1);
        state.displayNameWidth = 5;

        for (int user = 0; user < terminalCount; ++user)
        {
            if (!is_active_game_user(user, sessions))
            {
                continue;
            }
            state.sortedPositions[static_cast<std::size_t>(user)] = -2;
            const auto *player = players.get_player(user);
            if (!player)
            {
                continue;
            }
            const auto first = bounded(player->name, 11).size();
            const auto last = bounded(player->name + 11, 19).size();
            state.displayNameWidth = std::max(state.displayNameWidth, first + last + 1);
        }
        state.displayNameWidth = std::min<std::size_t>(state.displayNameWidth, 29);
        assign_active_user_sort_positions(players, state);
    }

    // 0046e764. Remote requests load and announce a state-zero user exactly once,
    // then move the runtime entry to state two and rebuild the alphabetical list.
    void ensure_remote_user_entered(int user, PlayerRecords &players, ActiveUserListState &listState,
                                    RemoteUserEntryRuntime &runtime)
    {
        if (runtime.runtimeState(user) != 0)
        {
            return;
        }
        runtime.loadPlayer(user);
        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
        std::string entered;
        if (const auto *name = get_player_name(user, players))
        {
            entered += name;
        }
        entered += " just entered the Realm.\r";
        runtime.append(entered);
        runtime.tellGame(user, 1, 1, 0xff);
        runtime.setRuntimeState(user, 2);
        rebuild_active_user_order(runtime, players, listState);
    }

} // namespace wccmmud
