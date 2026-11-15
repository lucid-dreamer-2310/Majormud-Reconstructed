#pragma once

#include "game_methods.hpp"
#include "command_methods.hpp"

namespace wccmmud
{

    struct RoomChangeSettings
    {
            bool saveHitPointsOnType5Entry = false; // DLL byte 004790e8
    };

    class RoomChangeRuntime
    {
        public:
            virtual ~RoomChangeRuntime() = default;
            virtual void room_cast_on_user(int user, std::uint16_t spell) = 0;
    };

    // Recovered names for FUN_00416ac7 and FUN_00416ae6.
    std::uint32_t get_player_room(int user, PlayerRecords &players);
    void set_player_room(int user, std::uint32_t room, std::uint32_t map, std::uint8_t skipEntryEffects,
                         PlayerRecords &players, RoomRecords &rooms, const RoomChangeSettings &settings,
                         RoomChangeRuntime &runtime);

    class TitleFormatter
    {
        public:
            virtual ~TitleFormatter() = default;
            // Imported depad's behavior is provided by the host, not guessed here.
            virtual void depad(std::string &text) = 0;
    };

    // Recovered name for FUN_0046d968. Returns owned text instead of global scratch.
    std::string get_class_title(std::uint32_t classId, std::int32_t level, std::uint8_t sex, ClassRecords &classes,
                                TextBlockTable &blocks, TitleFormatter &formatter);

    class CharacterRuntime : public TitleFormatter
    {
        public:
            virtual std::uint8_t accountSex(int user) = 0; // uacoff(user)->byte at +0xd5
            // Children of roll_stats, reached through defaults so controlled comparisons can record them.
            virtual void rollSecondaryStats(int user, PlayerRecords &players, SpellRecords &spells, RaceRecords &races,
                                            ClassRecords &classes, ItemRecords &items, DynamicPlayerStats &dynamic);

            virtual std::string classTitle(std::uint32_t classId, std::int32_t level, std::uint8_t sex,
                                           ClassRecords &classes, TextBlockTable &blocks)
            {
                return get_class_title(classId, level, sex, classes, blocks, *this);
            }
    };

    void roll_stats(int user, PlayerRecords &players, SpellRecords &spells, RaceRecords &races, ClassRecords &classes,
                    ItemRecords &items, DynamicPlayerStats &dynamic, TextBlockTable &blocks, CharacterRuntime &runtime);

    class RoomBroadcast : public BufferedGameOutput
    {
        public:
            // Original tell_room order is map, room; remaining arguments retain their
            // numeric identities until the full broadcaster is reconstructed.
            virtual void tell_room(std::uint32_t map, std::uint32_t room, int argument3, int argument4, int argument5,
                                   std::uint8_t argument6, std::uint8_t argument7, std::uint8_t argument8) = 0;
    };

    void display_entry_movement(int excludedExit, std::uint32_t room, std::uint32_t map, RoomRecords &rooms,
                                RoomBroadcast &output);
    // The first argument is only null-checked by this DLL body.
    void display_movement(const void *movementContext, const RoomRecord *room, int excludedExit, PlayerRecords &players,
                          GameSessions &sessions, BufferedGameOutput &output);
    // Both DLL bodies require a valid room: visible_exit calls the secret helper
    // before its own apparent null check. Indices must be within the ten exits.
    bool secret_visible_exit(const RoomRecord &room, std::size_t exit);
    bool visible_exit(const RoomRecord &room, std::size_t exit);
    // Recovered semantic name for FUN_00420e4c, used by cmd_move before delay.
    bool player_can_move_direction(const PlayerRecord *player, std::size_t direction, RoomRecords &rooms);

    struct RoomEntrySettings
    {
            std::uint8_t combatRoomPolicy = 0;    // DLL 004906c9; value 2 bypasses flag 1
            bool arenaTransitionsEnabled = false; // DLL 004790e8
    };

    class RoomEntryRuntime : public BufferedGameOutput, public GameSessions, public PlayerRecords, public RoomRecords
    {
        public:
            virtual std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t ownerUser,
                                                  std::int32_t monsterNumber, std::int32_t argument5,
                                                  std::int32_t maximumActive, std::int32_t sourceUser,
                                                  std::int32_t argument8, bool fromSpell) = 0;

            // Verified children, separable so a check can record them; the defaults call the production methods.
            virtual void killAutocombatAgainst(int target, AutocombatState &combat)
            {
                kill_autocombat_against(target, combat, *this, *this);
            }

            virtual void killAutocombat(int user, bool clampEnergy, AutocombatState &combat)
            {
                kill_autocombat(user, clampEnergy, combat, *this);
            }
    };

    bool user_allowed_in_room(int user, std::uint32_t room, std::uint32_t map, std::int32_t previousRoomType,
                              bool skipRestrictions, AutocombatState &combat, const EvilEntry *evil,
                              const RoomEntrySettings &settings, RoomEntryRuntime &runtime);

    struct HostDisplayCapabilities
    {
            std::uint8_t flagsAtD0 = 0;
            std::uint8_t columnsAtD1 = 0;
            std::uint8_t rowsAtD3 = 0;
    };

    void display_remaining_character_points(const PlayerRecord &player, std::uint32_t pointsUsed,
                                            const HostDisplayCapabilities &display, BufferedGameOutput &output);
    void knock_player_down(int user, PlayerRecord *player, PlayerRecords &players, RoomBroadcast &output);
    std::string_view get_hp_colour(std::int32_t current, std::int32_t maximum, std::size_t style);
    void display_spell_desc(std::uint32_t number, SpellRecords &spells, BufferedGameOutput &output);

} // namespace wccmmud
