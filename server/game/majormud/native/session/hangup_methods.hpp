#pragma once

#include "runtime_helpers.hpp"

namespace wccmmud
{

    struct HangupSettings
    {
            bool arenaRoomExemption = false;     // DAT_004790e8
            std::uint8_t lossPolicy = 0;         // DAT_00482d68
            std::int16_t recoveryHitPoints = 0;  // DAT_00482cf0
            std::uint8_t minimumLossPercent = 0; // DAT_00482d91
            std::uint8_t maximumLossPercent = 0; // DAT_00482d92
            std::uint8_t maximumItemsLost = 0;   // DAT_00482d93
    };

    class HangupRuntime : public BufferedGameOutput,
                          public PlayerRecords,
                          public RoomRecords,
                          public ItemRecords,
                          public GameSessions,
                          public RandomSource,
                          public UserLeaveRuntime
    {
        public:
            virtual void clearForgetList(int user) = 0;
            virtual void savePlayer(int user) = 0;
            virtual void clearPlayer(int user) = 0;
            virtual bool hasCurrentHostUser() const = 0;
            virtual std::int32_t currentHostModule() const = 0;
            virtual std::uint8_t currentHostFlags() const = 0;
            virtual std::uint8_t offHostFlags(int user) const = 0;
            virtual std::int32_t offHostSubstate(int user) const = 0;
            virtual void removeItemFromInventory(int user, std::uint32_t item, std::int32_t &uses) = 0;
            virtual int addItemToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden,
                                      std::int32_t uses) = 0;
            virtual void tellGame(int excludedUser, std::int32_t argument2, std::uint8_t argument3,
                                  std::uint8_t argument4) = 0;
            virtual void checkKillUser(PlayerRecord &player, int user) = 0;

            // 004091ac. Defaults to cleanup_when_user_leaves over this runtime.
            virtual void cleanupWhenUserLeaves(int user)
            {
                cleanup_when_user_leaves(user, *this, *this);
            }

            virtual void rebuildActiveUserOrder() = 0;
            virtual void setRuntimeState(int user, std::uint8_t state) = 0;
    };

    void ljngame_huprou(int user, AutocombatState &combat, const HangupSettings &settings, HangupRuntime &runtime);

} // namespace wccmmud
