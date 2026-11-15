#pragma once

#include "character_methods.hpp"
#include "misc_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    struct MoveUserSettings
    {
            RoomChangeSettings roomChange{};
            RoomEntrySettings roomEntry{};
            CurrencyRates currencyRates{};
    };

    // Host and still-large game operations used by move_user.  The inherited
    // record interfaces let the recovered arithmetic and field mutations remain
    // in this translation unit while WGServer output and other large methods stay
    // behind explicit adapter calls.
    class MoveUserRuntime : public RoomEntryRuntime,
                            public ItemRecords,
                            public UserAbilities,
                            public RandomSource,
                            public RoomChangeRuntime
    {
        public:
            virtual bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *player) = 0;
            virtual void stopFollowing(int leaderUser, int followerUser) = 0;
            virtual bool giveMonstersFreeAttack(int user) = 0;
            virtual void displayEntryMovement(int excludedExit, std::uint32_t room, std::uint32_t map) = 0;
            virtual void displayRoomDescription(int user, std::uint8_t includeLongDescription, std::uint8_t peekMode,
                                                int excludedExit) = 0;
            virtual void handleFollowingMonsters(int user, std::uint32_t map, std::uint32_t room,
                                                 std::uint32_t direction) = 0;
            virtual bool addonAvailable(std::uint32_t addonOrMap) = 0;
            virtual void deductItemCharge(int user, const ItemRecord &item, std::int32_t &uses) = 0;
            virtual void prfPrompt(int user) = 0;
            // Type-10 exits call clrprf and then redundantly restore prfptr to prfbuf
            // and write a NUL. Keep that direct host-buffer operation observable.
            virtual void resetOutputBufferPointer() = 0;
            virtual void tell_room(std::uint32_t map, std::uint32_t room, int argument3, int argument4, int argument5,
                                   std::uint8_t argument6, std::uint8_t argument7, std::uint8_t argument8) = 0;
    };

    // Recovered export at 00417692. Direction is deliberately unchecked: the DLL
    // indexes every ten-entry exit/direction table before validating the value.
    std::uint8_t move_user(int user, std::uint32_t direction, int mode, MovementModeState &movement,
                           AutocombatState &combat, const EvilEntry *evil, MessageCache &messages,
                           const CurrencyNames &currencyNames, const MoveUserSettings &settings,
                           MoveUserRuntime &runtime);

} // namespace wccmmud
