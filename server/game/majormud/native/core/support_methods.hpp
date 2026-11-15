#pragma once

#include "command_methods.hpp"
#include "record_caches.hpp"

#include <memory>
#include <string>

namespace wccmmud
{

    bool user_being_dragged(int user, PlayerRecords &players, GameSessions &sessions);
    void stop_dragging_user(int user, PlayerRecords &players, GameSessions &sessions);

    // Direct database reads, not cache lookups. Only the low 16 key bits are used.
    // Each helper returns its own shared buffer, overwritten by the next same-kind call.
    const char *get_race_name(std::uint32_t number, RecordDatabase &database);
    const char *get_class_name(std::uint32_t number, RecordDatabase &database);

    class MonsterNameMatcher
    {
        public:
            virtual ~MonsterNameMatcher() = default;
            // Preserve WGSERVER's samein semantics; it is not assumed to be strcmp.
            virtual std::int16_t samein(const char *query, const char *name) = 0;
    };

    std::uint32_t find_monster_in_memory(const char *query, LogicalRecordCache<MonsterRecord> &monsters,
                                         MonsterNameMatcher &text);

    std::uint32_t get_last_item_number(RecordDatabase &database);
    std::uint32_t get_last_known_monster_number(RecordDatabase &database);
    std::uint32_t get_last_room_number(RecordDatabase &database);
    std::uint16_t get_last_spell_number(RecordDatabase &database);
    std::uint32_t get_last_active_monster_number(RecordDatabase &database);
    const SpellRecord *get_spell_from_name(const char *query, SpellRecords &spells, RecordDatabase &database,
                                           TextPrimitives &text);

    // Search a null-terminated string pointer table. The DLL stops after 1000
    // entries even if the table has no terminator.
    int match_string(const char *query, const char *const *choices, bool exact, TextPrimitives &text);

    bool valid_class_number(std::int32_t number);
    bool valid_race_number(std::int32_t number);

    // Recovered name for FUN_00416c89.
    const char *get_player_name(int user, PlayerRecords &players);
    std::uint32_t find_any_action_target(const char *query, std::int32_t *targetType, GameSessions &sessions,
                                         PlayerRecords &players, LogicalRecordCache<MonsterRecord> &monsters,
                                         MonsterNameMatcher &monsterText, TextPrimitives &text);

    // Semantic pool nodes: DLL nodes hold a record pointer at +0 and next at +4.
    // The pool owns returned buffers; callers own checked-out buffers until they
    // pass them to free_spell_data. Never return a cache-owned SpellRecord here.
    struct SpellCopyNode
    {
            std::unique_ptr<SpellRecord> record;
            std::unique_ptr<SpellCopyNode> next;
    };

    struct SpellCopyPool
    {
            std::unique_ptr<SpellCopyNode> head; // DLL 00490998
    };

    // Recovered name for FUN_00476ef4. New buffers are zeroed; reused ones are not.
    SpellRecord *acquire_spell_copy_buffer(SpellCopyPool &pool);
    SpellRecord *alloc_get_spell_data(std::uint32_t number, SpellRecords &spells, SpellCopyPool &pool);
    void free_spell_data(SpellRecord *&record, SpellCopyPool &pool);

    class EvilEntryReleaser
    {
        public:
            virtual ~EvilEntryReleaser() = default;
            // Equivalent to galfree for a detached semantic node. Must return normally
            // without reentering or mutating the remaining list.
            virtual void release(EvilEntry *entry) = 0;
    };

    class EvilEntryMemory : public EvilEntryReleaser
    {
        public:
            // Equivalent to alczer(0x18): return a zero-initialized semantic node.
            virtual EvilEntry *allocateZeroed() = 0;
    };

    struct EvilPointState
    {
            EvilEntry *entries = nullptr; // native 00488180
            int terminalCount = 0;
            std::uint8_t gameMode = 0;             // native 004906c9
            bool restrictedLifestyleRules = false; // native 00482dcc
    };

    class EvilPointRuntime : public PlayerRecords, public BufferedGameOutput, public EvilEntryMemory
    {
        public:
            virtual void updateAllowedWornItems(PlayerRecord &player, int user) = 0;
    };

    std::uint8_t add_evil_points(int user, int otherUser, std::int32_t points, std::uint8_t timer, std::uint8_t mode,
                                 EvilPointState &state, EvilPointRuntime &runtime);

    class EvilTimerOutput
    {
        public:
            virtual ~EvilTimerOutput() = default;
            virtual void append(std::string_view text) = 0;
    };

    // Recovered name for FUN_0044e90f.
    EvilEntry *allocate_evil_entry(EvilEntryMemory &memory);
    void add_evil_timer(int user, int otherUser, std::uint8_t timer, std::int32_t retaliation, std::uint8_t mode,
                        EvilEntry *&head, EvilEntryMemory &memory);
    void remove_single_timer(int user, int otherUser, int terminalCount, EvilEntry *&head, EvilEntryReleaser &memory);
    void display_evil_timers(const PlayerRecord *viewer, int user, const EvilEntry *head, PlayerRecords &players,
                             EvilTimerOutput &output);
    // Recovered name for FUN_0044e98e. Retains an expired head when the list starts
    // with multiple nodes, matching the DLL. Requires an acyclic list.
    void cleanup_evil_timers(EvilEntry *&head, EvilEntryReleaser &memory);
    void decrement_evil_timers(int user, EvilEntry *&head, EvilEntryReleaser &memory);

    class ForgiveRuntime : public PlayerRecords, public BufferedGameOutput, public EvilEntryReleaser
    {
        public:
            virtual bool privilegedCurrentUser() const = 0;
            virtual void updateAllowedWornItems(PlayerRecord &player, int user) = 0;
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                   std::int32_t &targetType, std::uint32_t &auxiliary,
                                                   std::int32_t &ordinal, std::uint32_t flags) = 0;
            virtual void prfPrompt(int user) = 0;
    };

    bool attempt_to_forgive(int targetUser, int forgivingUser, EvilEntry *&head, ForgiveRuntime &runtime);
    bool cmd_forgive(PlayerRecord *player, EvilEntry *&head, MultipleOptions &options, ForgiveRuntime &runtime);

} // namespace wccmmud
