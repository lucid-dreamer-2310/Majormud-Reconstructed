#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    class PlayerListingRuntime : public BufferedGameOutput
    {
        public:
            // Native rstmbk call used after rejecting the wrong spell-list command.
            virtual void resetMessageBlock() = 0;
    };

    class UserScanRuntime : public BufferedGameOutput, public PlayerRecords, public GameSessions
    {
        public:
            // The native 20-byte runtime table stores a display ordinal at +8.
            virtual std::int32_t scanOrder(int terminal) const = 0;
            // Host user byte +1 bit 0x40 hides a user from the ordinary scan.
            virtual bool hiddenFromOrdinaryScan(int terminal) const = 0;
            virtual bool isInsideAutocombat(int terminal) const = 0;
            virtual void displayEvilTimers(const PlayerRecord &player, int terminal) = 0;
            virtual bool lawfulOverrideEnabled() const = 0;
            // Native rebuild_active_user_order supplies a width in [5, 29].
            virtual std::int32_t ordinaryNameWidth() const = 0;
    };

    // mode 0 is the ordinary player scan, 1 is the sysop scan, and 2 adds the
    // per-user evil timer details to the sysop scan.
    void display_scan_of_users(std::uint8_t mode, UserScanRuntime &runtime);

    void display_users_keys(int playerUser, PlayerRecords &players, ItemRecords &items, BufferedGameOutput &output);

    void display_users_spells(int playerUser, std::int32_t command, PlayerRecords &players, ClassRecords &classes,
                              SpellRecords &spells, PlayerListingRuntime &runtime);

} // namespace wccmmud
