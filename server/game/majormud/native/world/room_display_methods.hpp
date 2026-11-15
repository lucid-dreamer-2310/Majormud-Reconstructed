#pragma once

#include "character_methods.hpp"
#include "description_methods.hpp"
#include "game_methods.hpp"
#include "room_item_display_methods.hpp"
#include "visible_exit_display_methods.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace wccmmud
{

    struct RoomDisplaySettings
    {
            std::uint32_t defaultMapAfterInvalidRoom = 1; // DAT_00482cfc
            std::uint8_t deathFreeRoomPolicy = 0;         // DAT_004790e8; zero prints the warning
            std::uint32_t diagnosticSuffix = 1;           // DAT_00482c58
    };

    // Explicit dependencies of display_room_desc. The formatting callbacks retain
    // WGServer's imported spr/prf operations; the body passes their native values
    // in the order shown by the call sites.
    class RoomDisplayRuntime : public RoomDescriptionRuntime,
                               public GameSessions,
                               public PlayerRecords,
                               public RoomRecords,
                               public ItemRecords,
                               public MonsterRecords,
                               public UserAbilities,
                               public UserOutput,
                               public RandomSource,
                               public RoomItemDisplayFormatting,
                               public VisibleExitDisplayFormatting
    {
        public:
            // Native prf("The room is %s\r", description) is one formatter call.
            virtual void appendDarknessLine(const char *description)
            {
                std::string line("The room is ");
                line += description ? description : "";
                line += '\r';
                append(line);
            }

            virtual bool canSeeRoom(int user, const PlayerRecord *player, std::int32_t *light,
                                    std::string_view *description);
            virtual void displayLongRoom(RoomRecord *room);
            virtual void displayRoomItems(int user, RoomRecord *room);
            virtual void displayVisibleRoomExits(int user, RoomRecord *room);
            virtual void displayAdjacentMovement(PlayerRecord *player, RoomRecord *room, int excludedExit);
            virtual bool activeGameUser(int user);
            virtual std::uint8_t alreadyEvil(int user, int otherUser);
            virtual bool displayEvilStar(int user, int otherUser);
            virtual bool roomDebugEnabled(int user) const = 0; // runtime table + user*0x14
            // True when DAT_00482134 is zero, which is the native condition for logging
            // missing or inconsistent monster records.
            virtual bool monsterErrorDiagnosticsEnabled() const = 0;

            // The DLL calls two WGServer spr operations followed by prf for this line.
            // Keep that imported formatting chain in the runtime adapter.
            virtual void appendRoomDebugLine(const RoomRecord &room) = 0;

            // These are WGServer spr(format, ...) calls. The returned view must remain
            // valid until the immediately following internalError call completes.
            virtual std::string_view formatInvalidRoomDiagnostic(std::uint32_t room, std::uint32_t map) = 0;
            virtual std::string_view formatMissingMonsterDiagnostic(std::uint32_t monster, std::uint32_t room,
                                                                    std::uint32_t map, std::uint32_t suffix,
                                                                    int slot) = 0;
            virtual std::string_view formatMonsterRoomDiagnostic(std::uint32_t monster, std::uint32_t templateId,
                                                                 const char *name, std::uint32_t monsterRoom,
                                                                 std::uint32_t monsterMap, std::uint32_t room,
                                                                 std::uint32_t map, std::int32_t suffix) = 0;

            // Module globals consumed by display_items_in_room.
            virtual const CurrencyNames &currencyNames() const = 0;
            virtual std::string_view configuredRunicCurrencyName() const = 0;
            virtual RoomItemDisplayScratch &roomItemDisplayScratch() = 0;

            virtual MessageCache &messageCache() = 0;

            virtual const EvilEntry *evilEntries() const = 0;
    };

    // 00436f5d. The native callee reads four stack arguments. Some callers push a
    // fifth word and clean up 20 bytes, but display_room_desc never reads that word.
    void display_room_desc(int user, std::uint8_t includeLongDescription, std::uint8_t peekMode, int excludedExit,
                           const RoomDisplaySettings &settings, RoomDisplayRuntime &runtime);

} // namespace wccmmud
