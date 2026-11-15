#pragma once

#include "command_methods.hpp"
#include "record_caches.hpp"

#include <cstdint>
#include <string>

namespace wccmmud
{

    class StatRefreshRuntime : public GameSessions
    {
        public:
            virtual void calculateSecondaryStats(int user, std::uint8_t mode) = 0;
            virtual bool isValidTarget(const SpellRecord *spell, const PlayerRecord &source,
                                       const PlayerRecord &candidate, int sourceUser, int candidateUser,
                                       std::uint8_t &relationship) = 0;
    };

    void monster_update_room_users_stats(PlayerRecords &players, StatRefreshRuntime &runtime);
    // 0043fb9d passes the same spell pointer to is_valid_target; it is not a type ID.
    void update_room_users_stats(const SpellRecord *spell, int sourceUser, PlayerRecords &players,
                                 StatRefreshRuntime &runtime);

    void display_list_of_all_active_monsters(std::uint32_t firstNumber, std::uint32_t maximumToDisplay,
                                             MonsterRecords &monsters, RecordDatabase &database,
                                             BufferedGameOutput &output);

    // WG spr("%lu", number). Scalars for the outer row have already been
    // staged; a callback may still change bytes through its retained name pointer.
    class KnownMonsterCatalogOutput : public BufferedGameOutput
    {
        public:
            virtual std::string sprUnsignedLong(std::uint32_t number)
            {
                return std::to_string(number);
            }
    };

    void display_list_of_all_known_monsters(MonsterRecords &monsters, RecordDatabase &database,
                                            KnownMonsterCatalogOutput &output);
    void display_list_of_all_spells(SpellRecords &spells, RecordDatabase &database, BufferedGameOutput &output);
    void display_class_list(bool namesOnly, RecordDatabase &database, BufferedGameOutput &output);
    void display_race_list(bool namesOnly, RecordDatabase &database, BufferedGameOutput &output);

    class ItemListRuntime : public BufferedGameOutput
    {
        public:
            virtual void diagnosticLine(std::string_view text) = 0; // FUN_0043d005
    };

    void display_list_of_all_items(ItemRecords &items, RecordDatabase &database, ItemListRuntime &runtime);

    class DebugRoomRuntime : public KnownMonsterCatalogOutput,
                             public PlayerRecords,
                             public RoomRecords,
                             public MonsterRecords,
                             public ShopRecords
    {
        public:
            virtual std::string formatDate(std::uint16_t packedDate) = 0;
            virtual std::string formatTime(std::uint16_t packedTime) = 0;
            virtual void displayAllRestockingRequired(std::uint32_t shopNumber) = 0;
    };

    void display_debug_room_stats(std::uint32_t roomNumber, std::uint32_t mapNumber, int user,
                                  DebugRoomRuntime &runtime);

    void send_output_line(const char *text, BufferedGameOutput &output);

} // namespace wccmmud
