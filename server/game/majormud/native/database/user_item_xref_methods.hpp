#pragma once

#include "user_xref_methods.hpp"
#include "item_owner_methods.hpp"

namespace wccmmud
{

class UserItemXrefRuntime : public UserCleanupScanRuntime
{
    public:
        virtual int onlineUserNumber(std::string_view account) = 0;
        virtual bool loadPlayerByAccount(std::string_view account, PlayerRecord &scratch) = 0;
        virtual bool reacquirePlayerForUpdate(std::string_view account) = 0;
        virtual bool updatePlayer(const PlayerRecord &player) = 0;
        virtual ItemRecord *getItemForUpdate(std::uint32_t number) = 0;
        virtual std::string raceName(std::uint16_t raceId) = 0;
        virtual std::string className(std::uint16_t classId) = 0;
};

// 0045fb56. Runs one sysop polling step against the player Btrieve table.
void xref_users_items_polling_routine(UserCleanupScanState &state, UserItemXrefRuntime &runtime, RecordDatabase &owners,
                                      ItemOwnerRuntime &ownerRuntime);

} // namespace wccmmud
