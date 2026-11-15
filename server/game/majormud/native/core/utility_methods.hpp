#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string_view>

namespace wccmmud
{

    void display_hidden_exit_status(std::uint32_t flags, BufferedGameOutput &output);

    class MinuteDifferenceTrace
    {
        public:
            virtual ~MinuteDifferenceTrace() = default;

            virtual bool enabled() const
            {
                return true;
            }

            // These arguments retain the DLL's diagnostic order, which is different
            // from the arithmetic operand order.
            virtual void subtracting(std::uint32_t firstDay, std::uint32_t firstHour, std::uint32_t firstMinute,
                                     std::uint32_t secondDay, std::uint32_t secondHour, std::uint32_t secondMinute) = 0;
            virtual void returning(std::uint32_t minutes) = 0;
    };

    // Native diagnostic text for 00424011, emitted only when the caller's global
    // and current-user debug gates are both set.
    class GameMinuteDifferenceTrace final : public MinuteDifferenceTrace
    {
        public:
            GameMinuteDifferenceTrace(BufferedGameOutput &output, int user, std::function<bool()> enabled = {},
                                      std::function<int()> currentUser = {})
                : output_(output), user_(user), enabled_(enabled), currentUser_(currentUser)
            {
            }

            bool enabled() const override
            {
                return !enabled_ || enabled_();
            }

            void subtracting(std::uint32_t firstDay, std::uint32_t firstHour, std::uint32_t firstMinute,
                             std::uint32_t secondDay, std::uint32_t secondHour, std::uint32_t secondMinute) override;
            void returning(std::uint32_t minutes) override;

        private:
            BufferedGameOutput &output_;
            int user_;
            std::function<bool()> enabled_;
            std::function<int()> currentUser_;

            int targetUser() const
            {
                return currentUser_ ? currentUser_() : user_;
            }
    };

    std::uint32_t calc_minutes_difference(std::uint32_t laterDay, std::uint32_t laterPackedTime,
                                          std::uint32_t earlierDay, std::uint32_t earlierPackedTime,
                                          MinuteDifferenceTrace *trace = nullptr);

    std::uint32_t sort_spell_list(PlayerRecord *player, SpellRecords &spells);

    struct ComponentStringState
    {
            std::array<char, 40> buffer{}; // DLL shared scratch at 0049c2f4
    };

    const char *get_component_string(const char *components, std::uint8_t selection, std::uint8_t *selected,
                                     ComponentStringState &state, RandomSource &random);

    std::int32_t calculate_stealth_chance(const PlayerRecord &player, std::int32_t maximum, int currentUser,
                                          PlayerRecords &players, RoomRecords &rooms, GameSessions &sessions);

    std::int32_t apply_casting_cost_modifier(std::int32_t baseCost, const PlayerRecord *player,
                                             UserAbilities &abilities);

    std::uint32_t calculate_experience_percent(std::uint32_t earned, std::uint32_t required);
    std::uint32_t calculate_split_experience_percent(std::uint32_t earnedBillions, std::uint32_t earnedRemainder,
                                                     std::uint32_t requiredBillions, std::uint32_t requiredRemainder);
    std::int32_t calculate_race_stat_cost_component(std::int32_t points, std::int32_t costPerPoint = 1);
    std::int32_t compare_case_insensitive(const char *first, const char *second);

    class StoredPlayerRecords
    {
        public:
            virtual ~StoredPlayerRecords() = default;
            virtual bool loadByAccount(const char *account, PlayerRecord &player) = 0;
            virtual bool update(const PlayerRecord &player) = 0;
    };
    class RecordDatabase;

    bool can_user_change_race(const char *account, std::uint32_t *remaining, std::uint32_t maximumProgress,
                              StoredPlayerRecords &players);
    bool one_time_race_change(const char *account, std::uint16_t race, StoredPlayerRecords &players,
                              RecordDatabase &database);
    bool one_time_class_change(const char *account, std::uint16_t profession, StoredPlayerRecords &players,
                               RecordDatabase &database);

    std::int32_t display_users_hidden_in_room(int viewerUser, PlayerRecord *viewer, PlayerRecords &players,
                                              GameSessions &sessions, RandomSource &random, BufferedGameOutput &output);

} // namespace wccmmud
