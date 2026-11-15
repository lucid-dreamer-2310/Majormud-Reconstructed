#include "utility_methods.hpp"
#include "record_caches.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>

namespace wccmmud
{

    // 0043fef4. Addition and multiplication wrap at 32 bits. CDQ discards
    // the high product before signed division by 100, truncating toward zero.
    std::int32_t apply_casting_cost_modifier(std::int32_t baseCost, const PlayerRecord *player,
                                             UserAbilities &abilities)
    {
        const auto percent = abilities.get_user_ability_value(0xa5, -1, player, 0, nullptr);
        const auto lowProduct = (static_cast<std::uint32_t>(percent) + 100u) * static_cast<std::uint32_t>(baseCost);
        std::int32_t signedProduct;
        std::memcpy(&signedProduct, &lowProduct, sizeof(signedProduct));
        return signedProduct / 100;
    }

    // 0045a591. Both values are repeatedly halved only while the numerator is
    // above 100 and the denominator is above 10,000, limiting multiply overflow.
    std::uint32_t calculate_experience_percent(std::uint32_t earned, std::uint32_t required)
    {
        while (earned > 100 && required > 10000)
        {
            earned >>= 1;
            required >>= 1;
        }
        if (required == 0)
        {
            required = 1;
        }
        return earned * 100u / required;
    }

    // 0045a5c1. The DLL approximates a percentage between two split experience
    // values by selecting decimal scales from the billions and remainder ranges.
    // All intermediate products intentionally retain unsigned 32-bit wrapping.
    std::uint32_t calculate_split_experience_percent(std::uint32_t earnedBillions, std::uint32_t earnedRemainder,
                                                     std::uint32_t requiredBillions, std::uint32_t requiredRemainder)
    {
        std::uint32_t remainderDivisor = 0;
        std::uint32_t billionsMultiplier = 0;
        std::uint32_t numerator = 0;

        if (earnedBillions >= 1 && earnedBillions <= 10)
        {
            remainderDivisor = 10'000;
            billionsMultiplier = 100'000;
            numerator = earnedBillions * 10'000'000u;
            if (earnedRemainder > 100)
            {
                numerator += earnedRemainder / 100;
            }
        }
        else if (earnedBillions >= 11 && earnedBillions <= 100)
        {
            remainderDivisor = 100'000;
            billionsMultiplier = 1'000'000;
            numerator = earnedBillions * 1'000'000u;
            if (earnedRemainder >= 1'000)
            {
                numerator += earnedRemainder / 1'000;
            }
        }
        else if (earnedBillions >= 101 && earnedBillions <= 1'000)
        {
            remainderDivisor = 1'000'000;
            billionsMultiplier = 10'000;
            numerator = earnedBillions * 100'000u;
            if (earnedRemainder >= 10'000)
            {
                numerator += earnedRemainder / 10'000;
            }
        }
        else if (earnedBillions >= 10'000'000 && requiredRemainder < 100'000)
        {
            remainderDivisor = 1'000'000;
            billionsMultiplier = 100'000;
            numerator = earnedBillions * 100'000u;
            if (earnedRemainder != 0)
            {
                numerator += earnedRemainder / 10'000;
            }
        }
        else if (earnedRemainder < 1'000'000)
        {
            remainderDivisor = 100;
            billionsMultiplier = 1;
            numerator = earnedRemainder;
        }
        else
        {
            remainderDivisor = 10'000;
            billionsMultiplier = 1;
            numerator = earnedRemainder / 100;
        }

        std::uint32_t denominator = 0;
        if ((requiredBillions >= 1 && requiredBillions <= 10) || (requiredBillions >= 11 && requiredBillions <= 100) ||
            (requiredBillions >= 101 && requiredBillions <= 1'000))
        {
            denominator = requiredBillions * billionsMultiplier;
            if (requiredRemainder != 0)
            {
                denominator += requiredRemainder / remainderDivisor;
            }
        }
        else
        {
            denominator = requiredRemainder / remainderDivisor;
        }
        if (denominator == 0)
        {
            denominator = 1;
        }
        return numerator / denominator;
    }

    // 0044d39e. Used by the race diagnostic to price points in ten-point bands.
    // The native recursion caps the price at four character points per stat point.
    std::int32_t calculate_race_stat_cost_component(std::int32_t points, std::int32_t costPerPoint)
    {
        if (costPerPoint > 4)
        {
            costPerPoint = 4;
        }
        if (points <= 10)
        {
            return points * costPerPoint;
        }
        return costPerPoint * 10 + calculate_race_stat_cost_component(points - 10, costPerPoint + 1);
    }

    // 0046bb9e. This is the comparator supplied to the game's string sorter.
    std::int32_t compare_case_insensitive(const char *first, const char *second)
    {
        while (*first && *second)
        {
            const auto a = std::toupper(static_cast<unsigned char>(*first));
            const auto b = std::toupper(static_cast<unsigned char>(*second));
            if (a < b)
            {
                return -1;
            }
            if (a > b)
            {
                return 1;
            }
            ++first;
            ++second;
        }
        if (*first == '\0')
        {
            return *second == '\0' ? 0 : -1;
        }
        return 1;
    }

    // 0043bba3. Every set bit appends its label; the trailing newline and send
    // happen even when none of the recognized bits are set.
    void display_hidden_exit_status(std::uint32_t flags, BufferedGameOutput &output)
    {
        constexpr std::array<std::string_view, 14> labels{
            {"FLAG_PASSABLE ", "FLAG_NEED_SEARCH ", "FLAG_VISIBLE_SEARCHED ", "FLAG_VISIBLE_BLOCKED ",
             "FLAG_BLOCKED_1 ", "FLAG_BLOCKED_2 ", "FLAG_BLOCKED_3 ", "FLAG_BLOCKED_4 ", "FLAG_BLOCKED_5 ",
             "FLAG_BLOCKED_6 ", "FLAG_BLOCKED_7 ", "FLAG_BLOCKED_8 ", "FLAG_BLOCKED_9 ", "FLAG_BLOCKED_10 "}};
        for (std::size_t bit = 0; bit < labels.size(); ++bit)
        {
            if ((flags & (1u << bit)) != 0)
            {
                output.append(labels[bit]);
            }
        }
        output.append("\n");
        output.tell_user(output.currentUser());
    }

    void GameMinuteDifferenceTrace::subtracting(std::uint32_t firstDay, std::uint32_t firstHour,
                                                std::uint32_t firstMinute, std::uint32_t secondDay,
                                                std::uint32_t secondHour, std::uint32_t secondMinute)
    {
        output_.append("Subtracting " + std::to_string(static_cast<std::int32_t>(firstDay)) + "-" +
                       std::to_string(static_cast<std::int32_t>(firstHour)) + ":" +
                       std::to_string(static_cast<std::int32_t>(firstMinute)) + " from " +
                       std::to_string(static_cast<std::int32_t>(secondDay)) + "-" +
                       std::to_string(static_cast<std::int32_t>(secondHour)) + ":" +
                       std::to_string(static_cast<std::int32_t>(secondMinute)) + "\r");
        output_.tell_user(targetUser());
    }

    void GameMinuteDifferenceTrace::returning(std::uint32_t minutes)
    {
        output_.append("Returning " + std::to_string(minutes) + "\r");
        output_.tell_user(targetUser());
    }

    // 00424011. DOS packed times store the hour above bit 10 and the minute in
    // bits 5..10. Date values are treated as monotonically increasing day keys.
    std::uint32_t calc_minutes_difference(std::uint32_t laterDay, std::uint32_t laterPackedTime,
                                          std::uint32_t earlierDay, std::uint32_t earlierPackedTime,
                                          MinuteDifferenceTrace *trace)
    {
        const auto laterHour = laterPackedTime >> 11;
        const auto laterMinute = (laterPackedTime - (laterHour << 11)) >> 5;
        const auto earlierHour = earlierPackedTime >> 11;
        const auto earlierMinute = (earlierPackedTime - (earlierHour << 11)) >> 5;

        if (trace && trace->enabled())
        {
            trace->subtracting(laterDay, earlierHour, earlierMinute, earlierDay, laterHour, laterMinute);
        }
        if (laterDay < earlierDay || (laterDay == earlierDay && laterPackedTime < earlierPackedTime))
        {
            return 0;
        }

        std::uint32_t result = 0;
        if (laterDay == earlierDay)
        {
            result = (laterHour - earlierHour) * 60u + laterMinute - earlierMinute;
        }
        else
        {
            result = (23u - earlierHour) * 60u + (60u - earlierMinute) + laterHour * 60u + laterMinute +
                     (laterDay - earlierDay - 1u) * 1440u;
        }
        if (trace && trace->enabled())
        {
            trace->returning(result);
        }
        return result;
    }

    // 0043ab6c. This is the DLL's restart-on-swap bubble sort, including its
    // 500-swap cap and its unusual return value for lists containing holes.
    std::uint32_t sort_spell_list(PlayerRecord *player, SpellRecords &spells)
    {
        if (!player)
        {
            return 0;
        }
        std::uint32_t populatedPrefix = player->knownSpells[0] != 0 ? 1u : 0u;
        std::int32_t swaps = 0;
        std::int32_t index = 0;
        const auto limit = static_cast<std::int32_t>(player->maximumKnownSpells) - 1;
        while (index < limit && swaps < 500)
        {
            if (index == -1)
            {
                index = 0;
            }
            auto &firstId = player->knownSpells[index];
            auto &secondId = player->knownSpells[index + 1];
            if (firstId != 0 && secondId != 0)
            {
                populatedPrefix = std::max(populatedPrefix, static_cast<std::uint32_t>(index + 1));
                const auto *first = spells.get_spell_data(firstId);
                const auto *second = spells.get_spell_data(secondId);
                if (first && second &&
                    (second->requiredLevel < first->requiredLevel ||
                     (second->requiredLevel == first->requiredLevel && std::strcmp(second->name, first->name) < 0)))
                {
                    std::swap(firstId, secondId);
                    index = -1;
                    ++swaps;
                }
            }
            ++index;
        }
        return populatedPrefix;
    }

    // 0046cfd5. A zero selection chooses one of at most five pipe-delimited
    // components. Explicit selections are one based and are assumed valid by the
    // original callers.
    const char *get_component_string(const char *components, std::uint8_t selection, std::uint8_t *selected,
                                     ComponentStringState &state, RandomSource &random)
    {
        if (!components)
        {
            std::strcpy(state.buffer.data(), "N/A");
            return state.buffer.data();
        }

        std::array<const char *, 5> starts{};
        std::uint8_t count = 1;
        starts[0] = components;
        for (auto *cursor = components; *cursor != '\0'; ++cursor)
        {
            if (*cursor == '|' && count < starts.size())
            {
                starts[count++] = cursor + 1;
            }
        }
        const auto index = selection == 0 ? static_cast<std::uint8_t>(random.genrdn(0, count))
                                          : static_cast<std::uint8_t>(selection - 1);
        if (selected)
        {
            *selected = static_cast<std::uint8_t>(index + 1);
        }

        // The DLL blindly dereferences an out-of-range explicit selection. Return
        // an empty shared buffer instead of introducing undefined behavior here.
        if (index >= starts.size() || !starts[index])
        {
            state.buffer[0] = '\0';
            return state.buffer.data();
        }
        std::size_t length = 0;
        for (auto *cursor = starts[index]; *cursor && *cursor != '|' && length < 39; ++cursor)
        {
            state.buffer[length++] = *cursor;
        }
        state.buffer[length] = '\0';
        return state.buffer.data();
    }

    // 0046cc43. Shared by HIDE, SNEAK, and hidden movement checks.
    std::int32_t calculate_stealth_chance(const PlayerRecord &player, std::int32_t maximum, int currentUser,
                                          PlayerRecords &players, RoomRecords &rooms, GameSessions &sessions)
    {
        auto chance = static_cast<std::int32_t>(static_cast<std::int16_t>(player.stealth));
        if (player.encumbrancePercent > 66)
        {
            chance -= 10;
        }
        else if (player.encumbrancePercent > 33)
        {
            chance -= 5;
        }
        if ((player.flagsAt6F4 & 0x8000u) != 0)
        {
            chance = (chance * 2) / 3;
        }
        if (chance > 100)
        {
            chance = 100;
        }

        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, sessions) || user == currentUser)
            {
                continue;
            }
            const auto *other = players.get_player(user);
            if (other && other->roomNumber == player.roomNumber && other->mapNumber == player.mapNumber)
            {
                --chance;
            }
        }
        const auto *room = rooms.get_room_data(player.roomNumber, player.mapNumber);
        if (room)
        {
            for (const auto monster : room->monsterIds)
            {
                if (monster != 0)
                {
                    --chance;
                }
            }
        }
        if (maximum < chance)
        {
            chance = maximum;
        }
        return std::max(chance, 0);
    }

    namespace
    {
        std::uint32_t raceProgress(const PlayerRecord &player)
        {
            const auto half = static_cast<std::int32_t>(player.publicValueAt706) / 2;
            return static_cast<std::uint32_t>(half) + player.characterLifeAt7C0;
        }
    } // namespace

    // 0046cd2c. The signed saved-record version at +0x720 must reach 18. A first race change is
    // immediately allowed; later changes spend progress accumulated since the
    // baseline saved by one_time_race_change.
    bool can_user_change_race(const char *account, std::uint32_t *remaining, std::uint32_t maximumProgress,
                              StoredPlayerRecords &players)
    {
        if (remaining)
        {
            *remaining = maximumProgress;
        }
        PlayerRecord player{};
        if (!players.loadByAccount(account, player))
        {
            return false;
        }
        if (player.recordVersionAt720 < 18)
        {
            return false;
        }
        if ((player.flagsAt7D4 & 0x0080u) == 0)
        {
            return true;
        }
        if (player.raceChangeBaselineAt7DC == 0)
        {
            return false;
        }

        const auto earned = raceProgress(player) - player.raceChangeBaselineAt7DC;
        if (earned > maximumProgress)
        {
            return false;
        }
        if (remaining)
        {
            *remaining = maximumProgress - earned;
        }
        return true;
    }

    // 0046cdd7. The eligibility check is intentionally separate: the native
    // mutation method only verifies that both player and destination race exist.
    bool one_time_race_change(const char *account, std::uint16_t race, StoredPlayerRecords &players,
                              RecordDatabase &database)
    {
        PlayerRecord player{};
        if (!players.loadByAccount(account, player))
        {
            return false;
        }
        database.dfaSetBlk(RecordTable::race);
        RaceRecord destination{};
        const bool found = database.dfaAcqLock(&destination, sizeof destination, &race, sizeof race, 0, 5, 0);
        database.dfaRstBlk();
        if (!found)
        {
            return false;
        }
        player.raceId = race;
        if (player.raceChangeBaselineAt7DC == 0 && (player.flagsAt7D4 & 0x0080u) == 0)
        {
            player.raceChangeBaselineAt7DC = raceProgress(player);
        }
        player.flagsAt7D4 |= 0x0080u;
        player.characterPointsAt6E2 = 0xffffu;
        return players.update(player);
    }

    // 0046cee7. Class change shares the race-change flag but also clears the
    // one-byte hit-point-roll bonus at +0x724.
    bool one_time_class_change(const char *account, std::uint16_t profession, StoredPlayerRecords &players,
                               RecordDatabase &database)
    {
        PlayerRecord player{};
        if (!players.loadByAccount(account, player))
        {
            return false;
        }
        database.dfaSetBlk(RecordTable::profession);
        ClassRecord destination{};
        const bool found =
            database.dfaAcqLock(&destination, sizeof destination, &profession, sizeof profession, 0, 5, 0);
        database.dfaRstBlk();
        if (!found)
        {
            return false;
        }
        player.classId = profession;
        player.flagsAt7D4 |= 0x0080u;
        player.characterPointsAt6E2 = 0xffffu;
        player.hitPointBonusAt724 = 0;
        return players.update(player);
    }

    // 00436e52. Successfully spotted hidden users are forcibly revealed before
    // their names are appended; this routine leaves the completed line buffered.
    std::int32_t display_users_hidden_in_room(int viewerUser, PlayerRecord *viewer, PlayerRecords &players,
                                              GameSessions &sessions, RandomSource &random, BufferedGameOutput &output)
    {
        std::int32_t found = 0;
        if (!viewer)
        {
            return found;
        }
        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (!is_active_game_user(user, sessions) || user == viewerUser)
            {
                continue;
            }
            auto *hidden = players.get_player(user);
            if (!hidden || hidden->roomNumber != viewer->roomNumber || hidden->mapNumber != viewer->mapNumber ||
                hidden->movementBlockAt5F6 == 0)
            {
                continue;
            }
            if ((viewer->flagsAt6F4 & 0x2000u) == 0 &&
                random.genrdn(0, 100) >= static_cast<std::int32_t>(static_cast<std::int16_t>(viewer->perception)))
            {
                continue;
            }

            hidden->flagsAt6F4 |= 0x8000u;
            hidden->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
            hidden->movementBlockAt5F6 = 0;
            if (found++ == 0)
            {
                output.append("\x1b[[\x1b[1;31m| \b \b \b \b]");
                output.append(std::string("You see ") + hidden->name);
            }
            else
            {
                output.append(std::string(", ") + hidden->name);
            }
        }
        if (found > 0)
        {
            output.append(" hiding in the shadows.\r");
        }
        return found;
    }

} // namespace wccmmud
