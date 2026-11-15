#pragma once

#include "character_methods.hpp"
#include "economy_methods.hpp"
#include "equipment_methods.hpp"
#include "action_target_methods.hpp"

#include <optional>
#include <string>
#include <vector>

namespace wccmmud
{
    class ExperienceTrace;

    class ActionPrimitives : public TextPrimitives
    {
        public:
            // Imported 32-bit atol, including the host's whitespace/sign handling.
            virtual std::int32_t atol(const char *text) = 0;
    };

    class ActionTeleportRuntime : public RandomSource
    {
        public:
            virtual std::int32_t lngrnd(std::int32_t first, std::int32_t second) = 0;
            virtual void stopFollowing(int user, int follower) = 0;
            // Delegates to the already reconstructed set_player_room (00416ae6).
            virtual void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map) = 0;
    };

    class ActionMessageOutput : public RoomBroadcast
    {
        public:
            // Original prf receives message line 2 as its format and one player name.
            // This callback keeps formatting in the BBS adapter; line 1 stays literal.
            virtual void appendNameFormat(std::string_view format, const char *name) = 0;
    };

    class ActionTable
    {
        public:
            virtual ~ActionTable() = default;
            virtual bool first(ActionRecord &record) = 0;
            virtual bool next(ActionRecord &record) = 0;

            // 00460443 brackets acquisition with separate DFA block services. The
            // index can change during either callback, so neither owns a cached key.
            virtual void selectActionBlock()
            {
            }

            virtual void restoreActionBlock()
            {
            }

            virtual bool loadByName(const char *name, ActionRecord &record) = 0;
    };

    struct ActionNameEntry
    {
            std::string name;
            std::int32_t flags = 0;
    };

    struct ActionNameIndex
    {
            std::vector<ActionNameEntry> entries;
            // Explicit observed native global count, when it differs from storage.
            // Positive counts require that every accessed backing entry remains live.
            std::optional<std::int32_t> observedCount;
            std::int32_t count() const;
    };

    void initialize_ljngame_actions(ActionNameIndex &index, ActionTable &table);

    class ActionListOutput : public BufferedGameOutput
    {
        public:
            virtual void setTerminalMode(int user, std::uint32_t mode) = 0;

            // One native prf("%s ", name) service, including its callback boundary.
            virtual void appendActionName(const char *name)
            {
                std::string line(name);
                line += ' ';
                append(line);
            }
    };

    void display_list_of_actions(const ActionNameIndex &index, ActionListOutput &output);
    std::int32_t find_mud_action(const char *query, ActionRecord &destination, const ActionNameIndex &index,
                                 ActionTable &table, TextPrimitives &text);

    class ActionCommandRuntime : public ActionTargetRuntime, public RaceRecords, public ClassRecords
    {
        public:
            virtual ExperienceTrace *experienceTrace()
            {
                return nullptr;
            }

            virtual int argumentCount() const = 0;
            virtual char *argument(int index) = 0;
            virtual void prfPrompt(int user) = 0;
            virtual void tell_room(std::uint32_t map, std::uint32_t room, int argument3, int argument4, int argument5,
                                   std::uint8_t argument6, std::uint8_t argument7, std::uint8_t argument8) = 0;
            // The native `spr` accepts each action record field as a printf-style
            // format string. Keeping that formatter at the host boundary preserves
            // the original DAT-driven placeholder behavior.
            virtual std::string formatActionText(std::string_view format,
                                                 const std::vector<std::string_view> &arguments) = 0;
            // Verified children of handle_ljn_actions, separable so a check can record them; the defaults call the
            // production methods with this runtime.
            virtual std::int32_t findMudAction(const char *query, ActionRecord &destination,
                                               const ActionNameIndex &index, ActionTable &table);
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, char *query,
                                                   std::uint32_t *targetType, std::uint32_t *auxiliary, int *matchCount,
                                                   std::uint32_t flags, MultipleOptions &options);
            virtual void terminateMultipleMatches(MultipleOptions &options);
            virtual std::string substituteActionText(const char *source, const PlayerRecord &actor, int user,
                                                     const char *extra);
    };

    // Exported native name retained for the WCCACTS2 emote/action dispatcher.
    std::uint32_t handle_ljn_actions(const ActionNameIndex &index, ActionTable &table, MultipleOptions &options,
                                     ActionCommandRuntime &runtime);

    // Recovered names, in order: FUN_0046f360, FUN_0046f4a5, FUN_0046fff6,
    // FUN_00471c02. They are not original exported symbol names.
    void display_action_message(std::uint32_t message, int user, const PlayerRecord *player, MessageCache &messages,
                                ActionMessageOutput &output);
    // 0046f887: named or numeric action teleport; result 2 stops the action chain.
    std::uint8_t action_teleport(int user, PlayerRecord &player, const char *command, char *&next,
                                 ActionPrimitives &text, ActionTeleportRuntime &runtime);
    // 0046fdda: numbered player script flags, 1 through 64.
    std::uint8_t action_player_flag(int user, PlayerRecord &player, const char *command, char *&next,
                                    ActionPrimitives &text, MessageCache &messages, ActionMessageOutput &output);

    // Recovered semantic name for FUN_0046f3fa. This action verb spends copper;
    // an optional following number is a failure message ID.
    std::uint8_t action_deduct_copper(int user, const PlayerRecord *player, const char *command, char *&next,
                                      ActionPrimitives &text, PlayerRecords &players, MessageCache &messages,
                                      ActionMessageOutput &output, const CurrencyNames &names,
                                      CurrencyRates rates = {});
    std::uint8_t action_check_monster_template(int user, const PlayerRecord &player, const char *command, char *&next,
                                               ActionPrimitives &text, RoomRecords &rooms, MonsterRecords &monsters,
                                               MessageCache &messages, ActionMessageOutput &output);

    // next is null or points just after a temporarily NUL-replaced ':' in a
    // writable action string. Failure restores that colon and sets next=null.
    std::uint8_t action_checkspell(int user, const PlayerRecord &player, const char *command, char *&next,
                                   ActionPrimitives &text, TextBlockTable &blocks, ActionExecutor &actions);
    std::uint8_t action_learnspell(int user, const PlayerRecord &player, const char *command, char *&next,
                                   ActionPrimitives &text, PlayerRecords &players, SpellRecords &spells,
                                   ClassRecords &classes, EquipmentUseState &state, BufferedGameOutput &output);
    // FUN_0046f53a: mode 0 is a randomized testskill, nonzero is checkskill.
    std::uint8_t action_testskill(int user, const PlayerRecord &player, const char *command, char *&next,
                                  std::uint8_t mode, ActionPrimitives &text, TextBlockTable &blocks,
                                  ActionExecutor &actions, MessageCache &messages, ActionMessageOutput &output,
                                  RandomSource &random);
    std::uint8_t perform_random_text_block(int user, std::uint32_t block, TextBlockTable &blocks,
                                           ActionExecutor &actions, InputMatcher &input, ActionPrimitives &text,
                                           RandomSource &random);

    // Recovered semantic name for FUN_0046cd17.
    void perform_sysop_text_block(int user, TextBlockTable &blocks, ActionExecutor &actions,
                                  CommandTrace *trace = nullptr);

} // namespace wccmmud
