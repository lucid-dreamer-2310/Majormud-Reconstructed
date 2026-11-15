#pragma once

#include "player_runtime_views.hpp"

#include "game_methods.hpp"
#include "world_runtime.hpp"
#include "player_store.hpp"
#include "session_entry_methods.hpp"
#include "fullscreen_host_methods.hpp"
#include "topten_methods.hpp"
#include "user_polling_methods.hpp"
#include "name_validation_polling.hpp"
#include "sysop_command_methods.hpp"
#include "active_user_methods.hpp"
#include <functional>
#include <optional>
#include <memory>
#include "mail_methods.hpp"
#include <string>
#include <vector>

namespace wccmmud::runtime
{

    class CommandInput;
    struct HostFileListing;

    struct PlayerCommandState : PlayerRuntimeViews
    {
            PendingCommands pending{1};
            SessionEntryHostUser host{0, 0x82};
            SessionEntryAccess access;
            std::string customStatline;
            std::string userAlias; // WG display alias, independent of the stable account key.
            std::uint8_t userDailyValue = 0;
            std::uint8_t accountSex = 0; // Standalone WG account metadata, independent of player sex.
            std::string partyInviterName;
            std::uint8_t groupMessageState = 0;
            bool finalReroll = false;
            bool echo = true;
            char secretInputMask = '\0';
            std::size_t secretInputMaximumLength = 0;
            int terminalTextSwitch = 0;
            std::uint8_t terminalWidth = 0; // Native btumxi report width; zero restores the default.

            struct Pagination
            {
                    int first = 0, second = 0, third = 0;
                    std::string prompt;
            } pagination;

            // Host-only marker: a new HELP btuxnf call arms TCP paging for this send.
            std::uint64_t helpPagingSequence = 0;
            std::shared_ptr<HostFileListing> fileListing; // Imported WG transfer owns its open file/pause state.
    };

    struct PlayerCommandPeer
    {
            PlayerRecord *player = nullptr;
            bool *fighting = nullptr;
            PlayerCommandState *state = nullptr;
            AttackCommandState *attack = nullptr;
            std::string_view account;              // Host account identity, independent of player-record bytes.
            PlayerRecord *allocatedSlot = nullptr; // Native ptrblok record even when no host player is present.
    };

    // Worldgroup's register_textvar keeps registration order and a nullable
    // callback. Some consumers check the callback slot; fullscreen invocation
    // calls a found slot unconditionally in the original DLL.
    struct HostTextVariable
    {
            std::string name;
            std::function<const char *()> callback;
    };

    // Terminal slots remain stable for the lifetime of a TCP session. Empty
    // slots are retained so native drag/group/follow indices survive other logins.
    struct PlayerCommandHost
    {
            NativeScalar<int, NativeScalarCopy::retainBinding> currentUser = 0;
            std::vector<PlayerCommandPeer> peers;
            // The original get_player accepts index nterms despite allocating only
            // nterms records. Keep an owned guard for that unsafe pointer boundary.
            PlayerRecord playerGuard{};
            std::function<void(int, std::string_view)> emit;      // Native tell_user delivery.
            std::function<void(int, std::string_view)> emitBbs;   // Direct btuxmt.
            std::function<void(int, std::string_view)> emitExact; // Direct btuxct.
            // A module HELP caller's final send remains the return text on page abort.
            std::function<void(int, std::string_view)> rememberHelpReturnText;

            // Older controlled fixtures supply one observation sink for all transports.
            // Production binds both direct transports before installing native delivery.
            void transmitBbs(int user, std::string_view text) const
            {
                (emitBbs ? emitBbs : emit)(user, text.substr(0, text.find('\0')));
            }

            void transmitExact(int user, std::string_view bytes) const
            {
                (emitExact ? emitExact : emit)(user, bytes);
            }

            std::function<void(std::string_view)> logText;
            std::function<bool(int, std::string_view)> hasKey;
            std::function<void(std::string_view, std::string_view)> hostNotice;
            std::vector<HostTextVariable> textVariables;
            std::function<void(std::int32_t)> schedulePreload;
            std::function<std::string(int)> prompt;
            std::function<void(int)> save;
            std::function<void(int)> close;
            std::function<void(int)> clearTerminalOutput;
            std::function<void(int, int)> injectTerminalStatus;
            std::function<void(int)> clearTerminalInput;
            std::function<void(int, int)> setTrigger; // WG btutrg terminal input trigger.
            std::function<void(int, const std::string &)> execute;
            std::function<void(int, const std::string &)>
                submitInput;                                    // Ordinary host input, preserving delay/queue gates.
            std::function<void(int)> pollCharacterInput;        // Original 00402AAA -> 004088EC byte-input callback.
            std::function<void(std::int32_t)> pollUpdatePeriod; // Shared automatic update owner at 004029D7.
            std::function<void()> rebuildRankings;
            std::function<bool(int, const std::string &)> socialCommand;
            // A fighting flag alone does not contain native saved targets/queue state.
            AutocombatState *autocombat = nullptr;
            GangInvitationList *gangInvitations = nullptr;
            std::function<void(int, bool)> editCharacterStats;
            std::function<PlayerRecord *(int)> prepareMenuPlayer;
            int maximumConcurrentGameUsers = 0;
            bool persistentCharacterKey = false;
            bool blankLastNameAllowed = false;
            NameValidationState *nameValidation = nullptr;
            std::function<std::uint16_t()> today;
            std::function<std::uint16_t()> now;
            std::string mailServerNumber;
            std::optional<std::string> mailCopyRecipient;
            bool mailCopySuppressed = false;
            std::function<std::int32_t(SimpleMailMessage &, const char *, const char *)> sendSimpleMail;
            CommandInput *mailInput = nullptr; // Borrowed only inside MailInputScope.
            PlayerStore *store = nullptr;
            ActiveUserListState *activeUsers = nullptr; // Shared native alphabetical list.

            // Keep the in-memory character profile aligned with an offline table write;
            // saveRuntimeState otherwise re-saves its older native record at checkpoint.
            std::function<void(const PlayerRecord &)> mirrorStoredPlayer;
            TopTenList *rankings = nullptr;
    };

    // 004320d9 host projection. Host presence and native ptrblok allocation are
    // separate: a vacant valid terminal still has a zeroed player record.
    PlayerRecord *lookupNativePlayerSlot(PlayerCommandHost &host, int requested,
                                         const std::function<void(std::string_view, int)> &internalError);

    int findHostTextVariable(WorldRuntime &world, PlayerCommandHost &host, std::string_view name);
    std::uint32_t invokeHostTextVariable(PlayerCommandHost &host, int index);

    enum class PlayerReport
    {
        status,
        inventory,
        profile,
        spells,
        powers,
        abilities,
        users,
        evil,
        ordinaryUsers
    };
    // The target supplies the record; currentUser remains the report recipient.
    // Transfer the shared pending buffer without an extra send at the adapter boundary.
    void displaySharedPlayerReport(WorldRuntime &world, int target, PlayerReport report, RandomSource &random,
                                   PlayerCommandHost &host, std::string &pending);

    bool addSharedPlayerItem(WorldRuntime &world, int user, std::uint32_t number, std::int32_t uses, ItemRecord *item,
                             RandomSource &random, PlayerCommandHost &host, std::string &pending);

    bool hasPlayerCommandRoute(std::int32_t code);
    std::uint32_t handlePlayerCommand(WorldRuntime &world, PlayerRecord &player, const std::string &line,
                                      RandomSource &random, bool &fighting, AttackCommandState &attack,
                                      PlayerCommandHost &host, std::string *changedInput = nullptr);

    // execute_input calls cmd_quit directly for X without rewriting WG input.
    std::uint32_t quitPlayerCommand(WorldRuntime &world, PlayerRecord &player, RandomSource &random, bool &fighting,
                                    AttackCommandState &attack, PlayerCommandHost &host);

    void tickPlayerCommands(WorldRuntime &world, PlayerRecord &player, RandomSource &random, bool &fighting,
                            AttackCommandState &attack, PlayerCommandHost &host);
    // Native background callbacks retain pending output across users and calls.
    void tickSharedPlayerCommands(WorldRuntime &, RandomSource &, PlayerCommandHost &, std::string &pendingOutput);
    void pollSharedPlayerCommands(WorldRuntime &, RandomSource &, PlayerCommandHost &, std::string &pendingOutput);
    void queuePlayerCommand(const std::string &line, WorldRuntime &world, PlayerRecord &player, RandomSource &random,
                            bool &fighting, AttackCommandState &attack, PlayerCommandHost &host);
    bool handlePlayerSessionInput(WorldRuntime &world, const std::string &line, RandomSource &random,
                                  PlayerCommandHost &host);
    void pollPlayerCommands(WorldRuntime &world, PlayerRecord &player, RandomSource &random, bool &fighting,
                            AttackCommandState &attack, PlayerCommandHost &host);

} // namespace wccmmud::runtime
