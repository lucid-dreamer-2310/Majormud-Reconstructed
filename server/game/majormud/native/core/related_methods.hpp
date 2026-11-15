#pragma once

#include "command_methods.hpp"
#include "player_methods.hpp"
#include "record_caches.hpp"
#include "support_methods.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <optional>

namespace wccmmud
{

    using KaiPowerCache = std::array<std::uint32_t, 60>;
    void build_kai_power_cache(KaiPowerCache &cache, SpellRecords &spells, RecordDatabase &database);
    void update_kai_powers(int user, const KaiPowerCache &cache, PlayerRecords &players, SpellRecords &spells,
                           BufferedGameOutput &output);

    int dir_player_travelling_coord(int user, std::uint32_t room, std::uint32_t map, PlayerRecords &players,
                                    RoomRecords &rooms);
    int direction_player_travelling(int trackedUser, int viewerUser, PlayerRecords &players, RoomRecords &rooms);
    int dir_monster_travelling_coord(std::uint32_t monsterNumber, std::uint32_t room, std::uint32_t map,
                                     MonsterRecords &monsters, RoomRecords &rooms);

    // The second DLL argument is tested only for nonzero. Model that use directly.
    void rob_monster(std::uint32_t monsterNumber, bool itemSelected, const bool &restrictedLifestyleEnabled,
                     PlayerRecords &players, MonsterRecords &monsters, BufferedGameOutput &output);

    // Semantic replacement for the DLL's three-DWORD doubly linked list. Released
    // numbers are reused oldest first; fresh numbers continue after the highest
    // active-monster record observed on the first allocation.
    struct UniqueMonsterNumberState
    {
            std::deque<std::uint32_t> releasedNumbers;
            // The original singleton branch clears head, leaves tail pointing at its
            // allocated node and passes NULL to galfree. Retain that orphan for this
            // process; the raw pointer/allocator layout is outside this model. A new
            // insertion into the empty list replaces the stale tail reference.
            std::deque<std::array<std::uint32_t, 3>> orphanedSingleNodes;
            std::optional<std::uint32_t> staleTailNumber;
            std::uint32_t lastIssued = 0;
            std::uint32_t databaseAllocations = 0;
            std::uint32_t recycledAllocations = 0;
    };

    class UniqueMonsterNumberMemory
    {
        public:
            virtual ~UniqueMonsterNumberMemory() = default;
            // Logical GAL release boundary. Zero is the native NULL argument;
            // nonzero identifies the detached deque entry before removal. It is
            // an opaque integer, never a dereferenceable/freeable native node.
            virtual void galfree(std::uintptr_t opaqueNodeToken) = 0;
    };

    std::uint32_t get_unique_active_monster_number(UniqueMonsterNumberState &state, RecordDatabase &database,
                                                   UniqueMonsterNumberMemory &memory);
    // Compatibility for owned-container callers without an imported-memory
    // observer. Production generation supplies its runtime boundary explicitly.
    std::uint32_t get_unique_active_monster_number(UniqueMonsterNumberState &state, RecordDatabase &database);
    // Rebuild the initial free-number queue from gaps below maximumNumber.
    // Return convention matches the DLL: zero success, one allocation failure.
    int build_active_monster_number_list(UniqueMonsterNumberState &state, std::uint32_t maximumNumber,
                                         RecordDatabase &database);

    // Recovered semantic name for the local helper at 0046e7cc. An alternative
    // ends at NUL or '|'. Matching is case-insensitive and retains the DLL's
    // unusual persistent '*' state and word-boundary behavior.
    bool match_wildcard_alternative(const char *alternative, const char *input);
    bool wildcard_match(const char *alternatives, const char *input);

    // Original argument order is map, then room. Returns an exit index or -1.
    int pick_valid_random_direction(std::uint32_t map, std::uint32_t room, RoomRecords &rooms, RandomSource &random);

    class CharacterEnergyRuntime
    {
        public:
            virtual ~CharacterEnergyRuntime() = default;
            virtual void validateAutoCombat(int user) = 0;
    };

    void energy_update_character(int user, PlayerRecords &players, const AutocombatState &combat,
                                 CharacterEnergyRuntime &runtime);

    void delete_player(int user, PlayerRecords &players, RecordDatabase &database);
    void save_player(int user, PlayerRecords &players, RecordDatabase &database, BufferedGameOutput &output);

    const ItemRecord *get_item_from_name(const char *query, const ShopRecord *shop, int *matchCount, ItemRecords &items,
                                         RecordDatabase &database, TextPrimitives &text, MultipleOptions &options,
                                         BufferedGameOutput &output);
    const ItemRecord *get_shop_item_from_name(const char *query, const ShopRecord *shop, int *matchCount,
                                              ItemRecords &items, TextPrimitives &text, MultipleOptions &options,
                                              BufferedGameOutput &output);

    class UserNameConflictRuntime : public TextPrimitives
    {
        public:
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *text) = 0;
    };

    bool find_user_name(const char *proposedName, RecordDatabase &database, MonsterRecords &monsters,
                        UserNameConflictRuntime &runtime);

    class SpellbookSearchPrimitives : public TextPrimitives
    {
        public:
            // Equivalent to WGSERVER's lastwd; returns the last word within mutableText.
            virtual char *lastWord(char *mutableText) = 0;
    };

    const SpellRecord *find_spell_in_spellbook(int user, char *query, int *wordCount, bool allowFullName,
                                               int *matchCount, PlayerRecords &players, SpellRecords &spells,
                                               SpellbookSearchPrimitives &text, MultipleOptions &options,
                                               BufferedGameOutput &output);

    class PurgeCommandRuntime : public BufferedGameOutput
    {
        public:
            virtual int argumentCount() const = 0;
            virtual char *argument(int index) = 0;
            virtual void rstrin() = 0;
    };

    bool cmd_purge(PlayerRecord *player, int currentUser, PlayerRecords &players, SpellRecords &spells,
                   SpellbookSearchPrimitives &text, MultipleOptions &options, PurgeCommandRuntime &runtime);

    class ReusableBroadcastOutput : public BufferedGameOutput
    {
        public:
            virtual std::size_t bufferPosition() const = 0;
            virtual void rewindBuffer(std::size_t position) = 0;
            virtual void prf_prompt(int user) = 0;
    };

    int tell_group(std::uint8_t group, int excludedUser, GameSessions &sessions, PlayerRecords &players,
                   ReusableBroadcastOutput &output);
    int tell_gang(const char *gangName, GameSessions &sessions, PlayerRecords &players, TextPrimitives &text,
                  ReusableBroadcastOutput &output);

} // namespace wccmmud
