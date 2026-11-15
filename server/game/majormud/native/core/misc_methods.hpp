#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace wccmmud
{

    // Intentional empty/stub bodies in this DLL version.
    void display_next_topten_gang();
    std::uint32_t monster_rob_user(MonsterRecord *monster, const KnownMonsterRecord *known, int attackProfile,
                                   int targetUser, PlayerRecord *target);
    std::uint32_t cmd_killblow(PlayerRecord *player, std::uint32_t commandCode);
    std::uint32_t cmd_tame(PlayerRecord *player, std::uint32_t commandCode);
    bool cmd_mesmerize(const PlayerRecord *player);
    bool cmd_identity(const PlayerRecord *player);
    bool cmd_guard(const PlayerRecord *player);
    bool cmd_borrow(const PlayerRecord *player);
    bool cmd_repay(const PlayerRecord *player);

    // Additional native no-op feature hooks.  Names for unidentified bodies are
    // descriptive because the DLL does not export symbols for them.
    bool demo_keyword_hook();
    void menu_option_r_stub();
    void menu_option_p_stub();
    bool inactive_key_gate();
    void clear_user_item_cross_reference_status(char *status);

    // The original performs the cache lookup even though it always returns false.
    bool use_spell_target(const void *unusedItem, int unusedUser, std::uint32_t spellId, SpellRecords &spells);

    using SystemCycleCallback = void (*)();

    struct SystemCycleState
    {
            std::uint32_t flags = 0;                // DLL 00479648
            SystemCycleCallback callback = nullptr; // DLL 00479644
    };

    void majormud_syscyc(SystemCycleState &state);

    std::uint16_t packed_time_to_minutes(std::uint16_t packedTime);
    std::uint16_t minutes_to_packed_time(std::uint16_t minutes);

    // The native update-state probe is a three-byte constant-zero body.
    bool database_update_required();
    bool wccknows_file_exists();

    class AgentRegistrar
    {
        public:
            virtual ~AgentRegistrar() = default;
            virtual void registerAgent(const char *name) = 0;
    };

    void register_wccmmud_agent(AgentRegistrar &registrar);

    class HostMessageCatalog
    {
        public:
            virtual ~HostMessageCatalog() = default;
            virtual const char *scan(const char *path, const char *key) = 0;
    };

    // Recovered semantic name for FUN_00401a62. A successful positive detection
    // sets the flag; missing/negative probes do not clear an existing true value.
    void detect_subbbs_support(bool &supported, HostMessageCatalog &catalog, TextPrimitives &text,
                               const char *path = "tcplibm.msg");

    struct MapCell
    {
            std::uint32_t roomNumber = 0;
            std::array<std::uint32_t, 10> exitRooms{};
            // The DLL widens the room record's 16-bit exit types into this array.
            std::array<std::uint32_t, 10> exitTypes{};
            char roomTypeMarker = '\0';
            std::array<std::uint8_t, 3> padding{};
    };

    static_assert(sizeof(MapCell) == 0x58);
    using MapGrid = std::array<std::array<MapCell, 15>, 8>;
    MapCell &map_cell(MapGrid &grid, std::uint8_t row, std::uint8_t column);
    bool clear_map_grid(MapGrid &grid);

    struct MapTraversalState
    {
            MapGrid grid{};
            std::uint32_t mapNumber = 0;     // DLL 00499bcc
            std::int32_t recursionDepth = 0; // DLL 004878c0
            bool includeHiddenExits = false; // DLL 004790d4
    };

    void process_room(std::uint32_t roomNumber, int column, int row, MapTraversalState &state, RoomRecords &rooms);

    struct MovementModeState
    {
            bool dragging = false;
            std::int32_t draggingUser = -1;
            bool sneaking = false;
    };

    class MovementRuntime
    {
        public:
            virtual ~MovementRuntime() = default;
            // These void-declared DLL wrappers leave move_user's AL in EAX; their
            // fast_update_character caller tests that byte after the wrapper returns.
            virtual bool move_user(int user, std::uint32_t destination, int mode) = 0;
    };

    bool drag_user(int user, int draggingUser, std::uint32_t destination, MovementModeState &state,
                   MovementRuntime &runtime);
    bool sneak(int user, std::uint32_t destination, MovementModeState &state, MovementRuntime &runtime);

    class MapPrintRuntime : public BufferedGameOutput
    {
        public:
            virtual void beginMapOutputBlock() = 0;
            virtual void endMapOutputBlock() = 0;
    };

    void printmap(std::uint32_t roomNumber, std::uint32_t mapNumber, const char *ignoredTemporaryName,
                  bool showRoomNumbers, std::int8_t width, std::int8_t height, MapTraversalState &state,
                  RoomRecords &rooms, MapPrintRuntime &runtime);

    void display_recovery_mode_status(bool recoveryMode, int currentUser, BufferedGameOutput &output);
    void shuffle_mappings(int terminalCount, std::vector<std::uint8_t> &mappings, RandomSource &random);
    void shuffle_mappings(const std::function<int()> &readTerminalCount, std::vector<std::uint8_t> &mappings,
                          RandomSource &random);

    class PlayerIndex
    {
        public:
            virtual ~PlayerIndex() = default;
            virtual void selectPlayerTable() = 0;
            // Implements dfaQuery(name, key 1, operation 0x37), returning AX != 0.
            virtual bool queryName(const char *name, int keyNumber, int operation) = 0;
            virtual void restoreBlock() = 0;
    };
    class RecordDatabase;

    class DatabasePlayerIndex final : public PlayerIndex
    {
        public:
            explicit DatabasePlayerIndex(RecordDatabase &database) : database_(database)
            {
            }

            void selectPlayerTable() override;
            bool queryName(const char *name, int keyNumber, int operation) override;
            void restoreBlock() override;

        private:
            RecordDatabase &database_;
    };

    bool find_player(const char *name, PlayerIndex &players);
    bool rename_player_if_available(int user, char *requestedName, PlayerRecords &players, PlayerIndex &index);

    class UpdateDatabaseRuntime
    {
        public:
            virtual ~UpdateDatabaseRuntime() = default;
            virtual void close(std::uintptr_t handle) = 0;
    };

    struct UpdateDatabaseState
    {
            std::uintptr_t handle = 0;    // DLL 0048be10
            std::uint32_t currentKey = 0; // DLL 0048be14; close preserves this key
            std::uint8_t automatic = 0;   // DLL byte_0048be18
    };

    void close_update_db(UpdateDatabaseState &state, UpdateDatabaseRuntime &runtime);

    class ListingRuntime
    {
        public:
            virtual ~ListingRuntime() = default;
            virtual HostUserView &currentUserView() = 0;
            virtual std::int32_t gameModule() const = 0;
            virtual int currentUser() const = 0;
            virtual void prf_prompt(int user) = 0;
    };

    void end_listing(ListingRuntime &runtime);

} // namespace wccmmud
