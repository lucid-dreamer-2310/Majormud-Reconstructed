#pragma once

#include "equipment_methods.hpp"
#include "item_owner_methods.hpp"
#include "user_xref_methods.hpp"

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

            // Verified children reached through this runtime by default; the original-DLL runner records them.
            virtual void unequipItemAbilities(PlayerRecord &player, const ItemRecord &item)
            {
                unequip_apply_item_abilities(-1, &player, &item);
            }

            virtual void removeLogicalFromUser(ItemRecord &item, const PlayerRecord &player, RecordDatabase &owners,
                                               ItemOwnerRuntime &ownerRuntime)
            {
                remove_logical_from_user(&item, player.bbsName, owners, ownerRuntime);
            }
    };

    // 0045fb56. Runs one sysop polling step against the player Btrieve table.
    void xref_users_items_polling_routine(UserCleanupScanState &state, UserItemXrefRuntime &runtime,
                                          RecordDatabase &owners, ItemOwnerRuntime &ownerRuntime);

} // namespace wccmmud
