#pragma once

#include "character_methods.hpp"

namespace wccmmud
{

    struct LookCommandServices;

    // Descriptions, action-target resolution and room-entry policy remain separate
    // untranslated methods. Their callbacks make the reconstructed LOOK control
    // flow usable without pretending those other methods are finished.
    class LookCommandRuntime : public RoomBroadcast, public UserOutput, public RoomChangeRuntime
    {
        public:
            void tell(int user, std::string_view text) override
            {
                append(text);
                tell_user(user);
            }

            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            virtual std::uint32_t parse_command(std::int32_t &command, const char *token) = 0;
            // Must assign targetType on every path; the two other outputs are ignored
            // by LOOK except that ordinal is initialized to zero before this call.
            virtual std::uint32_t find_action_target(std::uint32_t room, std::uint32_t map, const char *query,
                                                     std::int32_t &targetType, std::uint32_t &auxiliary,
                                                     std::int32_t &ordinal, std::uint32_t flags) = 0;
            // The DLL reads the first four stack arguments. Existing callers also push
            // one unused fifth word, which this adapter keeps for call-site fidelity.
            virtual void display_room_desc(int user, std::uint8_t flag1, std::uint8_t flag2, int argument4,
                                           std::uint8_t ignoredCallerStackWord) = 0;
            virtual void user_allowed_in_room(int user, std::uint32_t room, std::uint32_t map, std::uint16_t type,
                                              std::uint8_t flag) = 0;
            virtual bool display_item_in_shop(int user, const char *query) = 0;
            virtual bool display_coin_description(int user, const char *query) = 0;
            virtual void display_user_desc(int user) = 0;
            virtual void display_monster_desc(std::uint32_t number) = 0;
            virtual void display_item_desc(std::uint32_t number) = 0;
            virtual void prf_prompt(int user) = 0;
            // Verified children, separable so a controlled check can record them; the defaults call the production
            // methods (defined with the services below).
            virtual bool lookCanSee(int user, const PlayerRecord &player, LookCommandServices &services);
            virtual bool lookInAutocombat(int user, const LookCommandServices &services);
            virtual std::int32_t lookMatchCombatTarget(int user, const char *query, std::int32_t &targetType,
                                                       LookCommandServices &services);
            virtual std::uint8_t lookSpecialCommand(int user, std::uint32_t block, LookCommandServices &services);
            virtual int lookNameMatches(const char *query, const char *name, LookCommandServices &services);
            virtual const MessageRecord *lookMessage(std::uint32_t number, LookCommandServices &services);
    };

    struct LookCommandServices
    {
            PlayerRecords &players;
            RoomRecords &rooms;
            SpellRecords &spells;
            MonsterRecords &monsters;
            GameSessions &sessions;
            UserAbilities &abilities;
            TextPrimitives &text;
            const AutocombatState &combat;
            MultipleOptions &multipleOptions;
            MessageCache &messages;
            TextBlockTable &blocks;
            InputMatcher &input;
            ActionExecutor &actions;
            const RoomChangeSettings &roomChanges;
            LookCommandRuntime &runtime;
            // The original special-command helper emits per-user diagnostic lines.
            CommandTrace *specialCommandTrace = nullptr;
    };

    bool cmd_look(PlayerRecord *player, LookCommandServices &services);

} // namespace wccmmud
