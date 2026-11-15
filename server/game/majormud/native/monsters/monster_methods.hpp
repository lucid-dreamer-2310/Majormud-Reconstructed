#pragma once

#include "action_helpers.hpp"
#include "long_text_methods.hpp"
#include "record_caches.hpp"

#include <cstdint>
#include <array>
#include <string>
#include <string_view>

namespace wccmmud
{

    class MonsterDeletionLog
    {
        public:
            virtual ~MonsterDeletionLog() = default;
            virtual void log(std::string_view text) = 0;
    };

    // Return convention matches the DLL: zero on a found cache record, one when
    // get_monster_data fails. A failed database query still clears a found slot.
    int delete_monster(std::uint32_t number, LogicalRecordCache<MonsterRecord> &monsters, RecordDatabase &database,
                       MonsterDeletionLog &log);

    bool check_monster_confusion(MonsterRecord *monster, MonsterRecords &monsterRecords, SpellRecords &spells,
                                 ItemRecords &items, MessageCache &messages, ActionMessageOutput &output,
                                 RandomSource &random);

    class MonsterFreeAttackRuntime : public RandomSource
    {
        public:
            virtual void attackMonsterUser(std::uint32_t monsterNumber, int user) = 0;
    };

    bool give_monsters_a_free_attack(int user, PlayerRecords &players, RoomRecords &rooms, MonsterRecords &monsters,
                                     TextPrimitives &text, MonsterFreeAttackRuntime &runtime);

    class MonsterQuestionRuntime : public LongTextRuntime
    {
        public:
            virtual bool diagnosticsEnabled(int user) const = 0;
    };

    void ask_monster_a_question(std::uint32_t monsterNumber, char *question, MonsterRecords &monsters,
                                TextBlockTable &blocks, ActionExecutor &actions, TextPrimitives &text,
                                MonsterQuestionRuntime &runtime);

    class MonsterDescriptionRuntime : public ActionMessageOutput
    {
        public:
            virtual bool monsterHasAbility(std::uint32_t ability, std::uint32_t number, const MonsterRecord &monster,
                                           const KnownMonsterRecord *known, MonsterRecords &monsters,
                                           SpellRecords &spells, ItemRecords &items);
            virtual std::int32_t monsterAbilityValue(std::uint32_t ability, std::uint32_t number,
                                                     const MonsterRecord *monster, const KnownMonsterRecord *known,
                                                     MonsterRecords &monsters, SpellRecords &spells,
                                                     ItemRecords &items);
            virtual std::int32_t spellAbilityValue(std::uint32_t ability, std::uint32_t number,
                                                   const SpellRecord *spell, SpellRecords &spells);
            virtual const MessageRecord *messageData(std::uint32_t number, MessageCache &messages);
            virtual std::string_view sprUnsignedLong(std::uint32_t value);
            virtual bool diagnosticsEnabled(int user) const = 0;
            virtual void internalError(std::string_view message, int user) = 0;
            virtual std::string_view abilityName(std::uint16_t ability) const = 0;
            virtual void setTerminalTextSwitch(int user, int value) = 0;
            virtual void depad(char *field) = 0;
            virtual void displayLongText(std::uint32_t textNumber, const char *substitution) = 0;

        private:
            std::string sprScratch_;
    };

    void display_monster_desc(std::uint32_t monsterNumber, MonsterRecords &monsters, SpellRecords &spells,
                              ItemRecords &items, MessageCache &messages, MonsterDescriptionRuntime &runtime);

    class MonsterLifecycleRuntime
    {
        public:
            virtual ~MonsterLifecycleRuntime() = default;
            // Semantic boundary for FUN_004298ec, invoked here with mode=true.
            virtual void retireMonster(MonsterRecord &monster, bool mode) = 0;
    };

    void dismiss_users_angels(int user, PlayerRecords &players, LogicalRecordCache<MonsterRecord> &monsters,
                              TextPrimitives &text, MonsterLifecycleRuntime &runtime);

    void slow_update_monster(MonsterRecord *monster, const std::uint32_t &updateStamp, RecordDatabase &database);

    struct RandomNameState
    {
            std::array<char, 30> value{};
    };

    const char *get_random_name(std::uint32_t textBlockNumber, const char *baseName, RandomNameState &state,
                                TextBlockTable &blocks, RandomSource &random);

} // namespace wccmmud
