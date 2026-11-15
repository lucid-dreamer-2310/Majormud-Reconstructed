#pragma once

#include "game_records.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wccmmud
{

// Logical Btrieve records returned by the game's database API. These are not
// offsets into the physical .dat file, which also contains Btrieve page data.
#pragma pack(push, 1)

    struct MessageRecord
    {
            std::uint32_t number;
            char line1[74];
            std::uint16_t unknownAfterLine1[4];
            char line2[74];
            std::uint16_t unknownAfterLine2[4];
            char line3[74];
            std::uint8_t trailing[14];
    };

    struct TextBlockRecord
    {
            std::uint16_t partNumber;
            std::uint8_t leadIn[14];
            std::uint32_t number;
            std::uint32_t linkTo;
            char encodedText[2000];
    };

    struct ActionRecord
    {
            char name[29];
            std::uint8_t afterName;
            char singleToUser[74];
            std::uint8_t unknown1[6];
            char singleToRoom[74];
            std::uint8_t unknown2[6];
            char userToUser[74];
            std::uint8_t unknown3[6];
            char userToOtherUser[74];
            std::uint8_t unknown4[6];
            char userToRoom[74];
            std::uint8_t unknown5[6];
            char monsterToUser[74];
            std::uint8_t unknown6[6];
            char monsterToRoom[74];
            std::uint8_t unknown7[6];
            char inventoryToUser[74];
            std::uint8_t unknown8[6];
            char inventoryToRoom[74];
            std::uint8_t unknown9[6];
            char floorItemToUser[74];
            std::uint8_t unknown10[6];
            char floorItemToRoom[74];
            std::uint8_t unknown388[6];
            std::int16_t flagsAt38E;
            std::uint8_t unknown390[0x3f2 - 0x390];
    };

#pragma pack(pop)

    static_assert(sizeof(MessageRecord) == 0x100);
    static_assert(offsetof(MessageRecord, line1) == 0x04);
    static_assert(offsetof(MessageRecord, line2) == 0x56);
    static_assert(offsetof(MessageRecord, line3) == 0xa8);
    static_assert(sizeof(TextBlockRecord) == 0x7e8);
    static_assert(offsetof(TextBlockRecord, number) == 0x10);
    static_assert(offsetof(TextBlockRecord, linkTo) == 0x14);
    static_assert(offsetof(TextBlockRecord, encodedText) == 0x18);
    static_assert(sizeof(ActionRecord) == 0x3f2);
    static_assert(offsetof(ActionRecord, singleToUser) == 0x1e);
    static_assert(offsetof(ActionRecord, floorItemToRoom) == 0x33e);
    static_assert(offsetof(ActionRecord, flagsAt38E) == 0x38e);

    // Native temporary text-block buffers use a linked list of reusable pointers.
    struct TextBlockBufferNode
    {
            std::unique_ptr<TextBlockRecord> record;
            std::unique_ptr<TextBlockBufferNode> next;
    };

    struct TextBlockBufferPool
    {
            std::unique_ptr<TextBlockBufferNode> head;
    };

    TextBlockRecord *acquire_text_block_buffer(TextBlockBufferPool &pool);
    void release_text_block_buffer(TextBlockRecord *record, TextBlockBufferPool &pool);

    // The three fields are addressed explicitly by callers; this accessor makes
    // that choice visible instead of hiding it inside get_message_data().
    std::string_view message_line(const MessageRecord &record, unsigned lineNumber);

    // C++ adapters for the game's Btrieve calls. A concrete adapter can use a
    // Btrieve engine or a separately decoded set of records.
    class MessageTable
    {
        public:
            virtual ~MessageTable() = default;
            virtual bool load(std::uint32_t number, MessageRecord &record) = 0;
            virtual void save(const MessageRecord &record) = 0;

            // load_message_into_buffer repairs occupancy before dfaRstBlk.
            virtual void finishLoad()
            {
            }
    };

    class TextBlockTable
    {
        public:
            virtual ~TextBlockTable() = default;

            // LONG display keeps WCCTEXT2 selected across all parts and callbacks.
            // Decoded content adapters need no database-stack operation.
            virtual void selectTextBlocks()
            {
            }

            virtual void resetTextBlocks()
            {
            }

            TextBlockBufferPool &textBlockBuffers()
            {
                return *textBuffers_;
            }

            void bindTextBlockBuffers(TextBlockBufferPool &buffers)
            {
                textBuffers_ = &buffers;
            }

            // Ghidra shows key operation 9: find the record at or after this key.
            virtual bool seekAtOrAfter(std::uint32_t number, std::uint16_t part, TextBlockRecord &record) = 0;

        private:
            TextBlockBufferPool localTextBuffers_;
            TextBlockBufferPool *textBuffers_ = &localTextBuffers_;
    };

    // 0043379c: low-level caller-owned buffer form. The table adapter normalizes
    // the Btrieve status to 0/1; the returned buffer keeps the native key, decoded
    // bytes, and final-byte terminator even when the search misses.
    int get_text_block_into(TextBlockTable &table, std::uint32_t number, std::uint16_t part,
                            TextBlockRecord *destination);

    class CommandTrace;

    class ActionExecutor
    {
        public:
            virtual ~ActionExecutor() = default;
            // The original parser mutates its input while splitting ':' commands.
            virtual std::uint8_t performMatchedAction(int user, std::string actions) = 0;

            // Text-action roots lend the actual mutable record line. Legacy observation
            // adapters can consume a copy; production interpreters preserve mutations.
            virtual std::uint8_t performMatchedActionBuffer(int user, char *actions)
            {
                return performMatchedAction(user, actions);
            }

            // The original text-action loop reads the current user's DEBUG byte.
            virtual CommandTrace *textActionTrace(int)
            {
                return nullptr;
            }
    };

    class InputMatcher
    {
        public:
            virtual ~InputMatcher() = default;
            virtual void reset() = 0;
            virtual bool matches(std::string_view pattern) = 0;
    };

    class CommandTrace
    {
        public:
            virtual ~CommandTrace() = default;
            virtual void actionLine(int user, int lineNumber, std::string_view text) = 0;
            virtual void inputPattern(int user, std::string_view pattern) = 0;
    };

    // 0x004032a8. Character points spent above the racial minimum for one stat.
    std::uint32_t stat_amount_used(std::uint32_t racialMinimum, std::uint32_t currentStat);

    // Semantic view of player currency at +0x610, +0x614, +0x618, +0x61c, +0x620.
    // This is not a complete player record or a raw-memory overlay.
    struct Currency
    {
            std::uint32_t runic = 0;
            std::uint32_t platinum = 0;
            std::uint32_t gold = 0;
            std::uint32_t silver = 0;
            std::uint32_t copper = 0;
    };

    struct CurrencyRates
    {
            // init__wccmmud initializes globals 0x482ce0..0x482cec to these values.
            std::uint32_t platinumPerRunic = 100;
            std::uint32_t goldPerPlatinum = 100;
            std::uint32_t silverPerGold = 10;
            std::uint32_t copperPerSilver = 10;
    };

    class PlayerCurrencySource
    {
        public:
            virtual ~PlayerCurrencySource() = default;
            // Return no value when get_player(user) would return null.
            virtual std::optional<Currency> currencyForUser(int user) = 0;
    };

    // 0x0041ed10. Copper total, preserving the DLL's unsigned overflow behavior.
    std::uint32_t convert_currency(Currency currency, CurrencyRates rates = {});

    // 0x0041eb84. Look up a player, returning zero if the player does not exist.
    std::uint32_t get_user_currency(int user, PlayerCurrencySource &players, CurrencyRates rates = {});

    // Adapters return null on a missing record. They own record storage, which must
    // remain valid for the duration of a method call, including terminal callbacks.
    class PlayerRecords : public PlayerCurrencySource
    {
        public:
            virtual PlayerRecord *get_player(int user) = 0;
            std::optional<Currency> currencyForUser(int user) override;
    };

    class ItemRecords
    {
        public:
            virtual ~ItemRecords() = default;
            virtual const ItemRecord *get_item_data(std::uint32_t number) = 0;
    };

    class SpellRecords
    {
        public:
            virtual ~SpellRecords() = default;
            virtual const SpellRecord *get_spell_data(std::uint32_t number) = 0;
    };

    class TerminalEcho
    {
        public:
            virtual ~TerminalEcho() = default;
            virtual void setEcho(int user, bool enabled) = 0;
    };

    void cleanup_currency(int user, PlayerRecords &players, CurrencyRates rates = {});
    // 0041ed8a returns zero on failure; success writes only AL=1, retaining the
    // upper 24 bits of the converted requested amount in EAX.
    std::uint32_t check_currency(int user, Currency requested, PlayerRecords &players, CurrencyRates rates = {});
    std::uint32_t get_coin_weight(int user, const PlayerRecord *player, PlayerRecords &players);

    // Semantic host view, not the BBS ABI. Offsets refer to usroff()'s record.
    struct HostUserView
    {
            std::uint8_t flagsAt02;
            std::int32_t moduleAt18;
            std::int32_t substateAt1C;
    };

    class GameSessions
    {
        public:
            virtual ~GameSessions() = default;
            virtual int terminalCount() const = 0;
            virtual HostUserView usroff(int user) = 0;
            virtual std::int32_t gameModule() const = 0;           // DAT_004913f4
            virtual std::uint8_t runtimeState(int user) const = 0; // 20-byte entry +0xc
    };

    // Recovered name for FUN_0046b93c.
    bool is_active_game_user(int user, GameSessions &sessions);
    // Recovered name for FUN_0046b9a4. Includes game users who have not reached
    // the active-game substate yet.
    bool is_present_game_user(int user, GameSessions &sessions);

    struct EmulationState
    {
            std::array<std::int32_t, 256> users{}; // DAT_00495ad0
    };

    void init_emulation(EmulationState &state);
    void start_emulation(int user, EmulationState &state);
    void stop_emulation(int user, EmulationState &state);

    class RoomRecords
    {
        public:
            virtual ~RoomRecords() = default;
            // DLL argument order is room THEN map; the logical key stores map THEN room.
            virtual RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) = 0;
    };

    class ShopRecords
    {
        public:
            virtual ~ShopRecords() = default;
            virtual ShopRecord *get_shop_data(std::uint32_t number) = 0;
    };

    class UserAbilities
    {
        public:
            virtual ~UserAbilities() = default;
            // The lighting call site loses EAX in Ghidra. The final argument receives
            // a SECOND ability's value, not extra data controlled by a bitmask.
            virtual std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                                        std::uint32_t secondaryAbility,
                                                        std::int32_t *secondaryValue) = 0;
    };

    class RaceRecords
    {
        public:
            virtual ~RaceRecords() = default;
            virtual const RaceRecord *get_race_data(std::uint32_t number) = 0;
    };

    class ClassRecords
    {
        public:
            virtual ~ClassRecords() = default;
            virtual const ClassRecord *get_class_data(std::uint32_t number) = 0;
    };

    // 0043d038. secondaryValue may be null; suppressor spells then return early.
    std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                        std::uint32_t secondaryAbility, std::int32_t *secondaryValue,
                                        PlayerRecords &players, SpellRecords &spells, RaceRecords &races,
                                        ClassRecords &classes, ItemRecords &items);
    bool user_has_ability(std::uint32_t ability, int user, const PlayerRecord *player, PlayerRecords &players,
                          SpellRecords &spells, RaceRecords &races, ClassRecords &classes, ItemRecords &items);

    class MonsterRecords
    {
        public:
            virtual ~MonsterRecords() = default;
            virtual const MonsterRecord *get_monster_data(std::uint32_t number) = 0;
            virtual const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) = 0;
    };

    std::int32_t get_monster_ability_value(std::uint32_t ability, std::uint32_t number, const MonsterRecord *monster,
                                           const KnownMonsterRecord *known, MonsterRecords &monsters,
                                           SpellRecords &spells, ItemRecords &items);
    // The DLL dereferences the supplied monster BEFORE attempting number lookup.
    // A reference expresses that input requirement; a null input crashes the DLL.
    bool monster_has_ability(std::uint32_t ability, std::uint32_t number, const MonsterRecord &supplied,
                             const KnownMonsterRecord *known, MonsterRecords &monsters, SpellRecords &spells,
                             ItemRecords &items);

    // Connect the recovered calculator to lighting (and future ability consumers).
    class RecordUserAbilities : public UserAbilities
    {
        public:
            RecordUserAbilities(PlayerRecords &players, SpellRecords &spells, RaceRecords &races, ClassRecords &classes,
                                ItemRecords &items)
                : players_(players), spells_(spells), races_(races), classes_(classes), items_(items)
            {
            }

            std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                                std::uint32_t secondaryAbility, std::int32_t *secondaryValue) override;

        private:
            PlayerRecords &players_;
            SpellRecords &spells_;
            RaceRecords &races_;
            ClassRecords &classes_;
            ItemRecords &items_;
    };

    class UserOutput
    {
        public:
            virtual ~UserOutput() = default;
            // Combines the original prf + tell_user pair; keep the supplied CR bytes.
            virtual void tell(int user, std::string_view text) = 0;
    };

    std::int32_t get_light_level(int user, const PlayerRecord *player, std::string_view &description,
                                 PlayerRecords &players, RoomRecords &rooms, GameSessions &sessions,
                                 UserAbilities &abilities);
    bool can_see(int user, const PlayerRecord *player, std::int32_t *light, std::string_view *description,
                 PlayerRecords &players, RoomRecords &rooms, GameSessions &sessions, UserAbilities &abilities,
                 UserOutput &output);
    void clear_search_flags(PlayerRecord *player, RoomRecord *room);

    class ExperienceTrace
    {
        public:
            virtual ~ExperienceTrace() = default;
            virtual void begin() = 0; // FUN_00476d84 opens a legacy log file
            virtual void end() = 0;   // FUN_00476daa closes it
    };

    struct Experience
    {
            std::uint32_t billions = 0;
            std::uint32_t remainder = 0;
    };

    std::uint32_t calc_exp_needed(std::int32_t level, std::int32_t modifier, ExperienceTrace *trace = nullptr);
    // Owned value replaces the DLL's eight-byte heap allocation.
    Experience new_calc_exp_needed(std::int32_t level, std::int32_t modifier);

    class ExperienceGainRuntime : public PlayerRecords, public RaceRecords, public ClassRecords
    {
        public:
            // The original callee preserves caller EDI until a positive-gain
            // threshold allocation replaces it. Direct root tests supply zero.
            virtual std::uint32_t *incomingExperienceRegister()
            {
                return nullptr;
            }

            virtual std::uint32_t *allocateExperiencePair() = 0;
            virtual void freeExperiencePair(std::uint32_t *pair) = 0;
            virtual GangRecord *getGangData(const char *name) = 0;
            virtual bool demoMode() const = 0;
            virtual std::int32_t experienceLevelOffset() const = 0;
            virtual void tellExperienceNeedsRestructure(int user) = 0;
            virtual void tellExperienceNeedsTraining(int user) = 0;
            virtual void tellExperienceGain(int user, std::uint32_t displayedAmount) = 0;
    };

    void add_experience(int user, std::uint32_t amount, bool display, ExperienceGainRuntime &runtime);

    std::uint32_t get_max_weight(int user, const PlayerRecord *player, PlayerRecords &players,
                                 UserAbilities &abilities);
    std::int32_t get_encumbrance_percent(int user, PlayerRecord *player, PlayerRecords &players,
                                         UserAbilities &abilities);
    std::uint32_t get_spell_match_type(const SpellRecord *spell);
    std::int32_t get_spell_random_modifier(const SpellRecord &spell, const PlayerRecord *player,
                                           UserAbilities &abilities);
    bool add_spell_to_spellbook(int user, std::uint32_t spellId, PlayerRecords &players);

    class DynamicPlayerStats
    {
        public:
            virtual ~DynamicPlayerStats() = default;
            virtual void update_dynamic_stats(PlayerRecord *player) = 0;
    };

    // The two single-ability helpers require a valid player in the DLL.
    void update_dynamic_with_ability(PlayerRecord &player, std::int32_t ability, std::int32_t value);
    void negate_dynamic_with_ability(PlayerRecord &player, std::int32_t ability);
    void update_dynamic_stats(PlayerRecord *player, SpellRecords &spells, RaceRecords &races, ClassRecords &classes,
                              ItemRecords &items);

    class RecordDynamicPlayerStats : public DynamicPlayerStats
    {
        public:
            RecordDynamicPlayerStats(SpellRecords &spells, RaceRecords &races, ClassRecords &classes,
                                     ItemRecords &items)
                : spells_(spells), races_(races), classes_(classes), items_(items)
            {
            }

            void update_dynamic_stats(PlayerRecord *player) override;

        private:
            SpellRecords &spells_;
            RaceRecords &races_;
            ClassRecords &classes_;
            ItemRecords &items_;
    };

    void calculate_secondary_stats(int user, std::uint8_t mode, PlayerRecords &players, SpellRecords &spells,
                                   RaceRecords &races, ClassRecords &classes, ItemRecords &items,
                                   DynamicPlayerStats &dynamic);

    // The original record searches compare full-width IDs against zero-extended
    // 16-bit slots; IDs above 65535 must not be truncated before comparison.
    void purge_spell_from_spellbook(PlayerRecord &player, std::uint32_t spellId);
    bool user_is_wearing(int user, std::uint32_t itemId, PlayerRecords &players);
    bool shop_sells_item(const ShopRecord *shop, const ItemRecord *item);
    bool item_is_in_stock(std::uint32_t itemId, const ShopRecord *shop);
    void add_delay(int user, std::uint8_t amount, PlayerRecords &players, TerminalEcho &terminal);
    bool delay_done(int user, PlayerRecords &players);
    void restructure_experience(PlayerRecord *player);

    std::int32_t get_item_ability_value(std::uint32_t abilityId, std::uint32_t itemId, const ItemRecord *item,
                                        ItemRecords &items);
    bool item_has_ability(std::uint32_t abilityId, std::uint32_t itemId, const ItemRecord *item, ItemRecords &items);
    std::int32_t get_spell_ability_value(std::uint32_t abilityId, std::uint32_t spellId, const SpellRecord *spell,
                                         SpellRecords &spells);
    bool spell_has_ability(std::uint32_t abilityId, std::uint32_t spellId, const SpellRecord *spell,
                           SpellRecords &spells);

    struct CurrencyNames
    {
            // Index 4 is replaced by a configured name during reload__wccmmud.
            std::array<std::string, 6> singular{{"copper farthing", "silver noble", "gold crown", "platinum piece",
                                                 "User Defined Currency Type ....", "Undefined"}};
            std::array<std::string, 6> plural{{"copper farthings", "silver nobles", "gold crowns", "platinum pieces",
                                               "User Defined Currency Type ....", ""}};
    };

    std::string_view proper_currency_name(std::int32_t amount, std::size_t currency, const CurrencyNames &names);
    // Shared decimal scratch string; the next call overwrites it (00495fe8).
    const char *get_damage_descriptor(std::int32_t damage);

    // Recovered 20-byte per-terminal runtime entry at DAT_004877e8.
    struct AutocombatEntry
    {
            std::int32_t targetUser = -1;
            std::int32_t targetMonster = 0xffff;
            std::int32_t attackType = 5;
            std::uint8_t casting = 0;
            std::uint8_t unknown0d[3]{};
            std::uint32_t spellId = 0;
    };

    static_assert(sizeof(AutocombatEntry) == 0x14);
    static_assert(offsetof(AutocombatEntry, targetMonster) == 4);
    static_assert(offsetof(AutocombatEntry, attackType) == 8);
    static_assert(offsetof(AutocombatEntry, casting) == 0x0c);
    static_assert(offsetof(AutocombatEntry, spellId) == 0x10);

    struct AutocombatState
    {
            explicit AutocombatState(std::size_t terminalCount);
            std::vector<AutocombatEntry> users;
            std::array<std::int32_t, 550> queue;
            std::size_t readCursor = 0;      // DAT_004877ec; init_autocombat does not reset
            std::size_t writeCursor = 0;     // DAT_004877f0
            std::int32_t attackTypeAtE0 = 5; // DAT_004877e0, set by attack dispatch
            std::int32_t attackTypeAtE4 = 5; // DAT_004877e4, copied by engage
            bool processing = false;         // DAT_004877f4
            bool restarting = false;         // DAT_004877f5
    };

    void init_autocombat(AutocombatState &state, std::size_t terminalCount);
    void clear_autocombat_info(int user, AutocombatState &state);
    void clear_backstab_attack_type(int user, AutocombatState &state);
    bool is_inside_autocombat(int user, const AutocombatState &state);
    bool is_combatting_user(int user, int target, const AutocombatState &state);
    bool is_combatting_monster(int user, int target, const AutocombatState &state);
    std::int32_t get_my_attack_type(int user, const AutocombatState &state);
    void kill_autocombat(int user, bool clampEnergy, AutocombatState &state, PlayerRecords &players);
    bool is_being_attacked(int target, const AutocombatState &state, GameSessions &sessions);
    std::int32_t attacker_type(int target, const AutocombatState &state, GameSessions &sessions);
    bool is_in_pvp_combat(int user, const AutocombatState &state, GameSessions &sessions);
    bool attacker_is_in_same_room(int user, const AutocombatState &state, PlayerRecords &players,
                                  GameSessions &sessions);

    class MonsterThreats
    {
        public:
            virtual ~MonsterThreats() = default;
            virtual bool monster_could_attack(int user, PlayerRecord *player) = 0;
    };

    class TextPrimitives
    {
        public:
            virtual ~TextPrimitives() = default;
            virtual std::int16_t sameto(const char *query, const char *text) = 0;
            virtual std::int16_t sameas(const char *first, const char *second) = 0;
            // BBS primitives must return valid pointers into the NUL-terminated text.
            virtual const char *skpwrd(const char *text) = 0;
            virtual const char *skpwht(const char *text) = 0;
    };

    int ljnsame(const char *query, const char *text, TextPrimitives &primitives);
    int h_ljnsame(const char *query, const char *text, TextPrimitives &primitives);
    std::int32_t match_combat_target(int user, const char *query, std::int32_t *targetType,
                                     const AutocombatState &state, PlayerRecords &players, MonsterRecords &monsters,
                                     TextPrimitives &primitives);
    int add_monster_to_room(RoomRecord *room, std::uint32_t roomNumber, std::uint32_t map, std::uint32_t monster,
                            RoomRecords &rooms);
    int take_monster_from_room(RoomRecord *room, std::uint32_t roomNumber, std::uint32_t map, std::uint32_t monster,
                               RoomRecords &rooms);
    int confirm_monster_in_room(std::uint32_t roomNumber, std::uint32_t map, std::uint32_t monster, RoomRecords &rooms);
    bool monster_could_attack(int user, PlayerRecord *player, PlayerRecords &players, RoomRecords &rooms,
                              MonsterRecords &monsters, SpellRecords &spells, ItemRecords &items,
                              TextPrimitives &primitives);

    class RecordMonsterThreats : public MonsterThreats
    {
        public:
            RecordMonsterThreats(PlayerRecords &players, RoomRecords &rooms, MonsterRecords &monsters,
                                 SpellRecords &spells, ItemRecords &items, TextPrimitives &primitives)
                : players_(players), rooms_(rooms), monsters_(monsters), spells_(spells), items_(items),
                  primitives_(primitives)
            {
            }

            bool monster_could_attack(int user, PlayerRecord *player) override;

        private:
            PlayerRecords &players_;
            RoomRecords &rooms_;
            MonsterRecords &monsters_;
            SpellRecords &spells_;
            ItemRecords &items_;
            TextPrimitives &primitives_;
    };

    bool can_sneak(int user, const AutocombatState &state, PlayerRecords &players, GameSessions &sessions,
                   MonsterThreats &monsters);
    void kill_autocombat_against(int target, AutocombatState &state, PlayerRecords &players, GameSessions &sessions);
    void kill_autocombat_against_monster(int target, AutocombatState &state, PlayerRecords &players,
                                         GameSessions &sessions);

    class ExperienceDistributionRuntime : public PlayerRecords
    {
        public:
            virtual int terminalCount() const = 0;
            virtual void addExperience(int user, std::uint32_t amount, bool display) = 0;
            virtual void displayAutocombatBroken(int user, bool display) = 0;
            // Verified child 0044c8c2, separable so a check can record it; the default calls kill_autocombat.
            virtual void killAutocombat(int user, bool clampEnergy, AutocombatState &combat);
    };

    void distribute_experience(int sourceUser, std::uint32_t amount, int targetUser, std::uint32_t targetMonster,
                               std::uint32_t roomNumber, std::uint32_t mapNumber, AutocombatState &combat,
                               ExperienceDistributionRuntime &runtime);

    // Recovered names for FUN_0044c555 and FUN_0044c58d. Full queues overwrite.
    int pop_autocombat(AutocombatState &state);
    void push_autocombat(int user, AutocombatState &state);
    void engage_autocombat(int user, int targetUser, int targetMonster, std::uint8_t casting, std::uint32_t spellId,
                           AutocombatState &state);

    // Untranslated attack/cast and BBS diagnostics are explicit dependencies.
    // Callbacks may update state (including enqueueing the next attack), but must
    // not resize the per-user vector. No automatic requeue is added by dispatch.
    class CombatRuntime
    {
        public:
            virtual ~CombatRuntime() = default;
            virtual void append(std::string_view text) = 0;
            virtual void tell_user(int user) = 0;
            virtual void display_autocombat_broken(int user, bool flag) = 0;
            virtual bool diagnosticsEnabled() const = 0;
            virtual std::uint8_t diagnosticMode(int user) const = 0; // runtime entry +0
            virtual int currentUser() const = 0;
            virtual void curusr(int user) = 0;
            virtual void clear_statistics() = 0;
            virtual void display_buffer_statistics() = 0;
            virtual SpellRecord *alloc_get_spell_data(std::uint32_t spellId) = 0;
            virtual void free_spell_data(SpellRecord *&spell) = 0;
            virtual void attack_user_user(int user, int target, bool flag) = 0;
            virtual void attack_user_monster(int user, std::uint32_t target) = 0;
            virtual void cast_user_target(SpellRecord *spell, int user, int target, bool flag1, bool flag2) = 0;
            virtual void cast_monster_target(SpellRecord *spell, int user, std::uint32_t target, bool flag) = 0;
            virtual void cast_no_target(SpellRecord *spell, int user, bool flag) = 0;
    };

    bool restart_autocombat(int user, std::uint8_t casting, AutocombatState &state, PlayerRecords &players,
                            MonsterRecords &monsters, ItemRecords &items, GameSessions &sessions,
                            CombatRuntime &runtime);
    bool do_autocombat_for_user(int user, AutocombatState &state, PlayerRecords &players, GameSessions &sessions,
                                CombatRuntime &runtime);
    void do_autocombat(AutocombatState &state, PlayerRecords &players, GameSessions &sessions, CombatRuntime &runtime);
    // FUN_0044c827 and FUN_0044cd97: separate backstab pass, preserving other users.
    bool do_backstab_autocombat_for_user(int user, AutocombatState &state, PlayerRecords &players,
                                         GameSessions &sessions, CombatRuntime &runtime);
    void do_backstab_autocombat(AutocombatState &state, PlayerRecords &players, GameSessions &sessions,
                                CombatRuntime &runtime);

    class RandomSource
    {
        public:
            virtual ~RandomSource() = default;
            // Preserve original arguments: imported genrdn's endpoint convention must
            // be supplied by the host adapter, not guessed as inclusive/exclusive here.
            virtual std::int32_t genrdn(std::int32_t first, std::int32_t second) = 0;
    };

    class EnergyDiagnostics
    {
        public:
            virtual ~EnergyDiagnostics() = default;
            virtual void shocst(std::string_view title, std::string_view message) = 0;
    };

    // Parameter roles beyond their arithmetic are not fully named yet. The first
    // original argument is unused; division in this method is UNSIGNED.
    std::int32_t compute_energy_used(std::uint32_t unused, std::int32_t factor1, std::int32_t factor2,
                                     std::int32_t numerator, std::int32_t modifier, std::int32_t addition,
                                     EnergyDiagnostics &diagnostics);
    void energy_update_monster(MonsterRecord &monster);

    struct AttackResult
    {
            std::int32_t outcome = 0; // 0=miss, 1=no damage, 2=hit, 3=defended, 4=critical
            std::int32_t damage = 0;
            std::int32_t damageCopy = 0;
            std::int32_t unknown0C = 0;
            std::int32_t defenderValueAt10 = 0;
            std::int32_t attackerValueAt14 = 0;
    };

    static_assert(sizeof(AttackResult) == 0x18);
    // Resets result even on null inputs, mutates attacker even when the attack
    // misses, and returns &result or null. Shared global scratch becomes explicit.
    AttackResult *calculate_attack(FighterView *attacker, const FighterView *defender, const AutocombatState &state,
                                   AttackResult &result, RandomSource &random);

    // Semantic linked-list view, not a binary overlay: native pointers can be 64-bit.
    // DLL node: user +0, otherUser +4, timer byte +8 (upper three bytes unknown), retaliation +0xc,
    // flags +0x10, next 32-bit pointer +0x14. Preserve order and duplicate nodes.
    struct EvilEntry
    {
            std::int32_t user;
            std::int32_t otherUser;
            std::int32_t timerAt08;
            std::int32_t retaliationAt0C;
            std::uint8_t flags;
            EvilEntry *next;
    };

    // Returned status: absent=0, bit0 clear=1, bit0 set=2, bits0+1 set=3.
    std::uint8_t already_evil(int user, int otherUser, const EvilEntry *head);
    std::uint8_t should_give_evil(int user, int otherUser, const EvilEntry *head);
    bool evil_for_robbing(int user, int otherUser, const EvilEntry *head);
    bool display_evil_star(int user, int otherUser, const EvilEntry *head);
    bool is_in_retaliation(int user, const EvilEntry *head);

    class MessageCache
    {
        public:
            // The original option defaults to 30 and accepts a range of 5..32767.
            MessageCache(std::uint32_t maxSlotIndex, MessageTable &table);

            // 0x00433678. Return the message with this ID, loading it on a miss.
            MessageRecord *get_message_data(std::uint32_t number);

            // Adjacent original cache methods. Invalid slots return null/false through
            // the owned-storage adapter in place of ptrblok failure behavior.
            MessageRecord *mem_get_message(std::uint16_t slot);

            std::uint32_t maximumSlotIndex() const
            {
                return maxSlotIndex_;
            }

            bool save_message_from_buffer(std::uint16_t slot);
            MessageRecord *load_message_into_buffer(std::uint32_t number, std::uint16_t slot);
            void clear_message(std::uint16_t slot, EnergyDiagnostics &diagnostics);
            void clear_messages_to_null(EnergyDiagnostics &diagnostics);
            void clear_messages_to_null(const std::int32_t &maximum, EnergyDiagnostics &diagnostics);

            std::uint32_t hits() const
            {
                return hits_;
            }

            std::uint32_t misses() const
            {
                return misses_;
            }

            std::uint32_t lastUsedSlot() const
            {
                return lastUsedSlot_;
            }

            // Host checkpoint replacement, not native clear_messages_to_null.
            void resetHostStorage();

            std::uint32_t occupied() const
            {
                return occupied_;
            }

            void clearStatistics()
            {
                misses_ = 0;
                hits_ = 0;
            }

        private:
            bool saveIfDirty(MessageRecord &record);

            std::uint32_t maxSlotIndex_;
            MessageTable &table_;
            std::vector<MessageRecord> slots_;
            // Native PE global 0048216c begins at -1.
            std::uint32_t lastUsedSlot_ = 0xffffffffu;
            std::uint32_t hits_ = 0;
            std::uint32_t misses_ = 0;
            std::uint32_t occupied_ = 0;
    };

    struct DecodedTextBlock
    {
            std::uint32_t number;
            std::uint16_t partNumber;
            std::uint32_t linkTo;
            std::string text;
    };

    // Recovered name for FUN_0044e376. Decodes the text payload at record +0x18.
    void decode_text_block_in_place(TextBlockRecord *record);

    // 0x0043379c. Locate one part and undo the text-byte +0x20 encoding.
    std::optional<DecodedTextBlock> get_text_block(TextBlockTable &table, std::uint32_t number, std::uint16_t part);

    // 0x00471a30. Match input against "pattern:actions" lines in a text block.
    std::uint8_t perform_special_command(int user, std::uint32_t blockNumber, TextBlockTable &blocks,
                                         InputMatcher &input, ActionExecutor &actions, CommandTrace *trace = nullptr);

    // 0x00471d55. Execute action lines without matching player input first.
    std::uint8_t perform_text_block_as_special_command(int user, std::uint32_t blockNumber, TextBlockTable &blocks,
                                                       ActionExecutor &actions, CommandTrace *trace = nullptr);

} // namespace wccmmud
