#pragma once

#include "combat_status_methods.hpp"
#include "gang_methods.hpp"
#include "item_inventory_methods.hpp"
#include "item_trail_methods.hpp"
#include "player_methods.hpp"
#include "runtime_helpers.hpp"
#include "spell_effect_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    class QuitCommandRuntime : public PlayerRecords,
                               public TextVariableRuntime,
                               public TerminalEcho,
                               public AutocombatDisplayRuntime
    {
        public:
            virtual void echonu(int user) = 0;
            virtual void setUserLock(int user, int value) = 0;
    };

    std::uint32_t cmd_quit(PlayerRecord *player, AutocombatState &autocombat, PendingCommands &pending,
                           GangInvitationList &invitations, TextPrimitives &text, QuitCommandRuntime &runtime);

    struct CommitSuicideSettings
    {
            std::uint32_t normalStartRoom = 1;       // DAT_00482cfc
            std::uint32_t evilStartRoom = 1;         // DAT_00482d00
            bool preserveExperienceOnReroll = false; // DAT_00482d98
    };

    class CommitSuicideRuntime : public RoomBroadcast,
                                 public PlayerRecords,
                                 public RoomRecords,
                                 public ItemRecords,
                                 public SpellRecords,
                                 public UserAbilities,
                                 public RecordDatabase,
                                 public ItemOwnerRuntime,
                                 public RoomItemPlacement,
                                 public UserLeaveRuntime,
                                 public SpellUpkeepRuntime,
                                 public TextBlockTable,
                                 public ActionExecutor,
                                 public PlayerBufferDiagnostics
    {
        public:
            virtual bool itemDropDiagnosticsEnabled() const = 0;
            virtual void echonu(int user) = 0;
            virtual void saveEvilPoints(int user) = 0;
            virtual std::uint16_t today() = 0;
            virtual void savePermanentInfo(int user, bool includeExperience) = 0;
            virtual void removeReroll(int user) = 0;
            virtual void removeFromGang(int user, const char *gangName) = 0;
            virtual void removeUsersBankbooks(int user) = 0;
            // Calls the reconstructed fullscreen-host exit operation. The native call
            // occurs after clear_player, so its player-capability gate normally fails.
            virtual void leaveFullscreenHostMode(int user) = 0;
            virtual void prfMenu(int user) = 0;
            // The DLL logs only when this integer is exactly one.
            virtual std::int32_t mudLogMode() const = 0;
            virtual void mudLog(std::string_view line) = 0;

            // Verified children, reached through default virtuals so a check can record them.
            virtual void suicideCleanupWhenUserLeaves(int user);
            virtual void suicideRemoveLogical(ItemRecord &item, PlayerRecord &player);
            virtual bool suicideDisposeInRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item,
                                              std::int32_t uses, ItemDisposalState &state);
            virtual bool suicideDisposeInTrail(std::uint32_t item, std::int32_t uses, const PlayerRecord &player);
            virtual void suicideUnequip(int user, PlayerRecord &player, const ItemRecord *item);
            virtual void suicideSpellUpkeep(int user, PlayerRecord &player, const SpellRecord *spell,
                                            std::int32_t value);
            virtual void suicideUpdateWeight(PlayerRecord &player, int user);
            virtual void suicideDeletePlayer(int user);
            virtual void suicideClearPlayer(int user);
            virtual void suicideTextBlock(int user, std::uint32_t block);
    };

    std::uint32_t commit_suicide(int user, ItemDisposalState &disposalState, const CommitSuicideSettings &settings,
                                 CommitSuicideRuntime &runtime);

    struct KillUserSettings
    {
            std::uint32_t normalStartRoom = 1;       // DAT_00482cfc
            std::uint32_t evilStartRoom = 1;         // DAT_00482d00
            std::int32_t lethalHealthThreshold = 0;  // DAT_00482cf0
            bool arenaRescueEnabled = false;         // DAT_004790e8
            bool preserveExperienceOnReroll = false; // DAT_00482d98
    };

    class KillUserRuntime : public CommitSuicideRuntime
    {
        public:
            virtual void savePlayer(int user) = 0;
            virtual void setHostSubstate(int user, std::int32_t substate) = 0;
            virtual void resetMessageBank() = 0;
    };

    std::uint32_t check_kill_user(PlayerRecord *suppliedPlayer, int user, ItemDisposalState &disposalState,
                                  const KillUserSettings &settings, KillUserRuntime &runtime);

} // namespace wccmmud
