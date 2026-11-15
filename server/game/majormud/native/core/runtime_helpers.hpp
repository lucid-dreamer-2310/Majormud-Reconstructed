#pragma once

#include "combat_command_methods.hpp"
#include "command_methods.hpp"
#include "game_methods.hpp"
#include "support_methods.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>

namespace wccmmud
{

    using FixedBuffer256 = std::array<std::uint8_t, 0x100>;

    struct FixedBufferPool256
    {
            std::array<std::unique_ptr<FixedBuffer256>, 4> slots{};
    };

    FixedBuffer256 *acquire_fixed_buffer_256(FixedBufferPool256 &pool);
    void release_fixed_buffer_256(FixedBuffer256 *buffer, FixedBufferPool256 &pool);

    // Semantic owner of the DLL's shared 100-byte INI line buffer. A successful
    // result remains valid until the next call on the same reader.
    class MudIniReader
    {
        public:
            const char *read(const char *key, TextPrimitives &text);

        private:
            std::array<char, 100> line_{};
    };

    // Recovered name for FUN_00476b4e and its exported forwarding wrapper.
    const char *read_mud_ini_value(const char *key, MudIniReader &reader, TextPrimitives &text);
    const char *get_mud_ini_value(const char *key, MudIniReader &reader, TextPrimitives &text);

    // 00472c02. An owned string replaces the DLL's shared 220-byte result buffer.
    // The native loop starts no new source character after 196 output bytes, but
    // permits the final expansion to pass that threshold.
    std::string substitute_string(const char *source, const PlayerRecord &player, int user, const char *extra,
                                  PlayerRecords &players, RaceRecords &races, ClassRecords &classes,
                                  CurrencyRates rates = {}, ExperienceTrace *experienceTrace = nullptr);

    class StatlineOutput : public BufferedGameOutput, public PlayerRecords, public RaceRecords, public ClassRecords
    {
    };

    void prf_custom_statline(const char *source, const PlayerRecord &player, int user, StatlineOutput &output,
                             CurrencyRates rates = {});

    struct WaitCycleState
    {
            std::uint8_t phase = 0;
    };

    void prf_wait_cycle(WaitCycleState &state, BufferedGameOutput &output);

    // Remove terminal backspaces in place and turn tabs into spaces.
    void cleanup_data_for_cs(char *text);

    class CoinDescriptionOutput : public BufferedGameOutput
    {
        public:
            // Equivalent to match_string(query, choices, false); -1 means no match.
            virtual int matchString(const char *query, const char *const *choices, bool exact) = 0;
    };

    bool display_coin_description(int user, const char *query, CoinDescriptionOutput &output,
                                  const CurrencyNames &currencyNames = {});
    void display_conversion_rates(int user, const CurrencyRates &rates, const CurrencyNames &names,
                                  BufferedGameOutput &output);

    class LongTextOutput
    {
        public:
            virtual ~LongTextOutput() = default;
            virtual void displayLongText(std::uint32_t textNumber, const char *suffix) = 0;
    };

    bool display_protected_reason(const PlayerRecord *player, RoomRecords &rooms, LongTextOutput &output);

    void show_current_emulations(const EmulationState &state, GameSessions &sessions, PlayerRecords &players,
                                 BufferedGameOutput &output);

    struct CharacterSaveState
    {
            std::int32_t cursor = 0;
    };

    class CharacterSaveRuntime : public GameSessions
    {
        public:
            virtual void savePlayer(int user) = 0;
    };

    void save_characters(CharacterSaveState &state, const std::int32_t &maximumSaves, CharacterSaveRuntime &runtime);

    int get_user_number_from_id(const char *accountName, GameSessions &sessions, PlayerRecords &players,
                                TextPrimitives &text);

    class FighterConstructionRuntime : public PlayerRecords,
                                       public RoomRecords,
                                       public GameSessions,
                                       public SpellRecords,
                                       public RaceRecords,
                                       public ClassRecords,
                                       public ItemRecords,
                                       public UserAbilities,
                                       public RandomSource,
                                       public EnergyDiagnostics
    {
        public:
            virtual ~FighterConstructionRuntime() = default;
            virtual MessageRecord *getMessageData(std::uint32_t number) = 0;
            virtual void internalError(std::string_view message, int user) = 0;
            virtual std::int32_t combatRatingPenalty() const = 0; // dword_482d28
            // Direct native call to move_player_to_fighter (0042a19d). Hosts keep this
            // default; a check overrides it to compare a caller with the child controlled.
            virtual bool movePlayerToFighter(PlayerRecord *player, FighterView *fighter, std::int8_t requestedMode,
                                             const AttackCommandState &attackState, bool &weaponTooFast);
    };

    std::uint8_t player_fighter_alignment_mode(const PlayerRecord &player);
    std::uint8_t monster_fighter_alignment_mode(const KnownMonsterRecord &monster);
    bool move_player_to_fighter(PlayerRecord *player, FighterView *fighter, std::int8_t requestedMode,
                                const AttackCommandState &attackState, bool &weaponTooFast,
                                FighterConstructionRuntime &runtime);

    // Children of move_monster_to_fighter, separable so a check can record them.
    class MonsterFighterChildren
    {
        public:
            virtual ~MonsterFighterChildren() = default;
            virtual std::int32_t abilityValue(std::uint32_t ability) = 0;       // 0043d71f, argument 0
            virtual bool hasAbility(std::uint32_t ability) = 0;                 // 0043d969, argument 0
            virtual const MessageRecord *messageData(std::uint32_t number) = 0; // 00433678
            // Receives the known-monster record the body looked up, before any ability query.
            virtual void setKnown(const KnownMonsterRecord *known) = 0;
    };

    bool move_monster_to_fighter(const MonsterRecord *monster, FighterView *fighter, std::int32_t attackIndex,
                                 std::int8_t requestedMode, const AttackCommandState &attackState,
                                 std::int32_t ratingPenalty, MonsterRecords &monsters, ItemRecords &items,
                                 MonsterFighterChildren &children);
    bool move_monster_to_fighter(const MonsterRecord *monster, FighterView *fighter, std::int32_t attackIndex,
                                 std::int8_t requestedMode, const AttackCommandState &attackState,
                                 std::int32_t ratingPenalty, MonsterRecords &monsters, SpellRecords &spells,
                                 ItemRecords &items, MessageCache &messages);
    bool is_weapon_too_fast_for_user(PlayerRecord *player, AttackCommandState &attackState,
                                     FighterConstructionRuntime &runtime);
    void display_attack_values(int user, PlayerRecords &players, AttackCommandState &attackState,
                               FighterConstructionRuntime &runtime, BufferedGameOutput &output);

    void show_health(int user, PlayerRecords &players, ClassRecords &classes, BufferedGameOutput &output);

    class PromptedGameOutput : public BufferedGameOutput
    {
        public:
            virtual void prf_prompt(int user) = 0;
    };

    void add_quest_exp(int user, std::uint32_t amount, bool display, PlayerRecords &players,
                       PromptedGameOutput &output);

    class SillySpellRuntime : public BufferedGameOutput
    {
        public:
            virtual void internalError(std::string_view message, int user) = 0;
    };

    void silly_spell(int user, const SpellRecord *spell, std::uint8_t targetType, SillySpellRuntime &runtime);

    class UserLeaveRuntime
    {
        public:
            virtual ~UserLeaveRuntime() = default;
            virtual void killAutocombatAgainst(int user) = 0;
            virtual void stopDraggingUser(int user) = 0;
            virtual void stopFollowing(int user, int leader) = 0;
            virtual void clearGangInvitations(int user, int invitation) = 0;
            virtual void dismissUsersAngels(int user) = 0;
            virtual void cleanupPendingCommands(int user) = 0;
            virtual void killAutocombat(int user, bool clampEnergy) = 0;
    };

    void cleanup_when_user_leaves(int user, PlayerRecords &players, UserLeaveRuntime &runtime);

} // namespace wccmmud
