#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace wccmmud
{
    class RecordDatabase;

    class PlayerBufferDiagnostics
    {
        public:
            virtual ~PlayerBufferDiagnostics() = default;
            virtual void invalidPlayerIndex(int requested, int terminalCount) = 0;
            virtual void showConstant(std::string_view title, std::string_view text) = 0;
    };

    // Semantic replacement for the alcblok/ptrblok player block. The extra guard
    // slot models get_player's inclusive upper bound without reproducing the DLL's
    // one-record overrun against an allocation of exactly nterms records.
    class PlayerBuffer final : public PlayerRecords
    {
        public:
            PlayerBuffer(int terminalCount, PlayerBufferDiagnostics &diagnostics);

            PlayerRecord *get_player(int user) override;

            int terminalCount() const
            {
                return terminalCount_;
            }

        private:
            int terminalCount_;
            PlayerBufferDiagnostics &diagnostics_;
            std::vector<PlayerRecord> records_;
    };

    void clear_player(int user, PlayerRecords &players, PlayerBufferDiagnostics &diagnostics);
    void clear_players_to_null(const int &terminalCount, PlayerRecords &players, PlayerBufferDiagnostics &diagnostics);

    class PromptRuntime : public BufferedGameOutput,
                          public GameSessions,
                          public PlayerRecords,
                          public RaceRecords,
                          public ClassRecords
    {
        public:
            virtual bool showPromptDiagnostics(int user) const = 0;
            virtual std::string_view customStatline(int user) const = 0;

            virtual ExperienceTrace *experienceTrace()
            {
                return nullptr;
            }
    };

    void prf_prompt(int user, PromptRuntime &runtime);

    // Recovered semantic names for the compact player accessor family at
    // 00416bfa..00416e3f.
    std::uint8_t get_talk_mode(int user, PlayerRecords &players);
    void set_talk_mode(int user, std::uint8_t mode, PlayerRecords &players);
    std::uint32_t get_player_map(int user, PlayerRecords &players);
    std::uint8_t toggle_player_byte_at_d4(int user, PlayerRecords &players);
    void set_group_id(int user, std::uint8_t group, PlayerRecords &players);
    std::uint8_t get_group_id(int user, PlayerRecords &players);
    void set_statline_mode(int user, std::uint8_t mode, PlayerRecords &players);
    std::uint8_t get_statline_mode(int user, PlayerRecords &players);
    void set_room_description_mode(std::uint8_t mode, int user, PlayerRecords &players);
    std::uint8_t get_room_description_mode(int user, PlayerRecords &players);

    bool set_player_race_if_valid(int user, std::uint16_t race, PlayerRecords &players, RecordDatabase &database);
    bool set_player_class_if_valid(int user, std::uint16_t profession, PlayerRecords &players,
                                   RecordDatabase &database);
    bool add_player_ability_value(PlayerRecord *player, std::int16_t ability, std::int16_t value);
    void display_player_abilities(int user, PlayerRecords &players, BufferedGameOutput &output);

    const char *subject_pronoun_capitalized(int user, PlayerRecords &players);
    const char *subject_pronoun(int user, PlayerRecords &players);
    const char *object_pronoun(int user, PlayerRecords &players);
    const char *possessive_pronoun(int user, PlayerRecords &players);

    class TextVariableRuntime
    {
        public:
            virtual ~TextVariableRuntime() = default;
            virtual int findTextVariable(std::string_view name) = 0;
            virtual std::uint32_t callTextVariable(int index) = 0;
    };

    // Recovered semantic names for FUN_0046c4b1, FUN_0046c4d9 and FUN_0046c4f0.
    std::uint32_t invoke_text_variable(std::string_view name, TextVariableRuntime &runtime);
    void pause_fullscreen_user(TextVariableRuntime &runtime);
    void unpause_fullscreen_user(TextVariableRuntime &runtime);

    class ExitInterruptionOutput : public BufferedGameOutput
    {
        public:
            virtual void prf_prompt(int user) = 0;
    };

    void stop_users_exit(int user, PlayerRecords &players, TextVariableRuntime &textVariables,
                         ExitInterruptionOutput &output);

} // namespace wccmmud
