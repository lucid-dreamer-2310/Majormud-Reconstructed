#pragma once

#include "command_methods.hpp"
#include "exit_spell_methods.hpp"
#include "game_methods.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace wccmmud
{

    struct AttackMessageTemplates
    {
            std::string attacker;
            std::string defender;
            std::string room;
    };

    void select_damage_attack_messages(std::uint32_t attackType, AttackMessageTemplates &messages);
    void select_plain_attack_messages(AttackMessageTemplates &messages);
    void select_dodged_attack_messages(AttackMessageTemplates &messages);

    struct AttackCommandState
    {
            std::int32_t attackTypeAt4877E0 = 5;
            std::int32_t attackTypeAt4877E4 = 5;

            void setBoth(std::int32_t value)
            {
                attackTypeAt4877E0 = value;
                attackTypeAt4877E4 = value;
            }
    };

    class AnyAttackRuntime : public CombatRuntime,
                             public BufferedGameOutput,
                             public PlayerRecords,
                             public RoomRecords,
                             public MonsterRecords,
                             public ItemRecords,
                             public GameSessions,
                             public DynamicPlayerStats,
                             public UserAbilities
    {
        public:
            virtual int currentUser() const override = 0;
            virtual void append(std::string_view text) override = 0;
            virtual void tell_user(int user) override = 0;
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                   std::int32_t &targetType, std::uint32_t &auxiliary,
                                                   std::int32_t &ordinal, std::uint32_t flags) = 0;
            virtual bool displayProtectedReason(const PlayerRecord &player) = 0;

            // Verified children, separable so a controlled check can record them; the defaults call the production
            // methods. The original discards the encumbrance result.
            virtual void encumbrance(PlayerRecord &player)
            {
                get_encumbrance_percent(-1, &player, *this, *this);
            }

            virtual bool inAutocombat(int user, const AutocombatState &combat)
            {
                return is_inside_autocombat(user, combat);
            }

            virtual void stopAutocombat(int user, bool clampEnergy, AutocombatState &combat)
            {
                kill_autocombat(user, clampEnergy, combat, *this);
            }

            virtual bool resumeAutocombat(int user, std::uint8_t casting, AutocombatState &combat)
            {
                return restart_autocombat(user, casting, combat, *this, *this, *this, *this, *this);
            }

            virtual bool combattingUser(int user, int target, const AutocombatState &combat)
            {
                return is_combatting_user(user, target, combat);
            }

            virtual std::int32_t currentAttackType(int user, const AutocombatState &combat)
            {
                return get_my_attack_type(user, combat);
            }
    };

    std::uint32_t cmd_any_attack(PlayerRecord *player, AttackCommandState &attackState, AutocombatState &autocombat,
                                 MultipleOptions &options, std::uint8_t combatRoomPolicy, AnyAttackRuntime &runtime);

    struct RandomAttackProfile
    {
            std::int32_t attackType = 10;      // native dword_481530
            std::int32_t secondaryValue = 100; // native dword_481534
    };

    // Recovered semantic name for FUN_0042bb43.
    void select_random_attack_profile(RandomAttackProfile &profile, RandomSource &random);

    class AttackCommandRuntime
    {
        public:
            virtual ~AttackCommandRuntime() = default;
            virtual bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *player) = 0;
            virtual std::uint32_t cmdAnyAttack(PlayerRecord &player, const char *target) = 0;
    };

    std::uint32_t cmd_attack(PlayerRecord *player, const char *target, AttackCommandState &state,
                             AttackCommandRuntime &runtime);
    std::uint32_t cmd_jumpkick(PlayerRecord *player, const char *target, AttackCommandState &state,
                               AttackCommandRuntime &runtime);
    std::uint32_t cmd_kick(PlayerRecord *player, const char *target, AttackCommandState &state,
                           AttackCommandRuntime &runtime);
    std::uint32_t cmd_punch(PlayerRecord *player, const char *target, AttackCommandState &state,
                            AttackCommandRuntime &runtime);

    class BackstabCommandRuntime : public AttackCommandRuntime, public BufferedGameOutput
    {
    };

    std::uint32_t cmd_backstab(PlayerRecord *player, const char *target, AttackCommandState &state, ItemRecords &items,
                               BackstabCommandRuntime &runtime);

    class SmashCommandRuntime : public AttackCommandRuntime, public BufferedGameOutput
    {
    };

    std::uint32_t cmd_smash(PlayerRecord *player, const char *target, AttackCommandState &state,
                            SmashCommandRuntime &runtime);

    class BashCommandRuntime : public AttackCommandRuntime,
                               public RoomBroadcast,
                               public RoomRecords,
                               public RandomSource,
                               public ExitUpdateScheduler
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *token) = 0;
            virtual bool isInsideAutocombat(int user) const = 0;
            virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
            virtual void killAutocombat(int user, bool clampEnergy) = 0;
            virtual void restartAutocombat(int user, std::uint8_t mode) = 0;
            virtual void addDelay(int user, std::uint8_t amount) = 0;
    };

    std::uint32_t cmd_bash(PlayerRecord *player, const char *attackTarget, AttackCommandState &state,
                           ExitUpdateQueue &updates, BashCommandRuntime &runtime);

    class AppraiseRuntime
    {
        public:
            virtual ~AppraiseRuntime() = default;
            virtual int argumentCount() const = 0;
            virtual const char *argument(std::size_t index) const = 0;
            virtual void rstrin() = 0;
            virtual void sellItem(std::uint32_t shopId, const char *item, bool appraiseOnly) = 0;
    };

    bool cmd_appraise(PlayerRecord *player, RoomRecords &rooms, AppraiseRuntime &runtime);

} // namespace wccmmud
