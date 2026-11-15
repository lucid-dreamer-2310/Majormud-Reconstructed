#pragma once

#include "dat_store.hpp"
#include "game_methods.hpp"
#include "status_runtime.hpp"
#include "world_runtime.hpp"
#include "player_command_runtime.hpp"
#include "background_runtime.hpp"
#include "module_clock.hpp"
#include "wccmmud_api.h"
#include "host_random.hpp"
#include "character_input_methods.hpp"
#include "startup_update_session.hpp"
#include "stat_editor_form.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace wccmmud::runtime
{
    class GameRuntime final : public RandomSource
    {
            // Focused host check observes private terminal topology after disconnect.
            friend struct GameRuntimeTerminalProbe;
            friend struct GameRuntimeUpdateProbe;

        public:
            bool initialize(const WccmmudConfig &config, std::string &error,
                            const std::filesystem::path *activeRecoveryMarker = nullptr);
            void checkpoint();
            void shutdown(bool retainRecoveryMarker = false);

            const std::filesystem::path &recoveryMarkerPath() const
            {
                return recoveryMarkerPath_;
            }

            bool connect(std::uint32_t sessionId);
            bool connectAccount(std::uint32_t sessionId, const std::string &account, std::uint8_t accountSex);
            void disconnect(std::uint32_t sessionId);
            bool submitLine(std::uint32_t sessionId, std::string line);
            bool submitBytes(std::uint32_t sessionId, const std::uint8_t *bytes, std::uint32_t length);
            void update(std::uint32_t elapsedMilliseconds);
            std::size_t readOutput(std::uint32_t sessionId, char *destination, std::size_t capacity);
            int sessionState(std::uint32_t sessionId) const;
            int inputMode(std::uint32_t sessionId) const;
            void setTerminalControlHandler(wccmmud_terminal_control_handler handler, void *context);
            void setMailService(const WccmmudMailService *service);
            DatStatistics statistics() const;

            std::int32_t genrdn(std::int32_t first, std::int32_t second) override;

        private:
            friend struct CacheDiagnosticTestAccess;
            void writeOperatorLog(std::string_view line);
            enum class LoginState
            {
                account,
                password,
                createAnswer,
                accountSex,
                mainMenu,
                characterName,
                race,
                characterClass,
                lawfulAnswer,
                statEditor,
                validatingName,
                rename,
                playing,
                closing,
            };

            struct CharacterProfile
            {
                    PlayerRecord native{};
                    bool nativeReady = false;
                    bool rerollProfileLoaded = false;
                    std::string account;
                    std::string name;
                    std::string givenName;
                    std::string familyName;
                    std::int16_t race = 1;
                    std::int16_t characterClass = 1;
                    std::uint8_t hairLength = 0;
                    std::uint8_t hairColor = 0;
                    std::uint8_t eyeColor = 0;
                    // DAT order: intellect, willpower, strength, health, agility, charm.
                    std::array<std::int16_t, 6> stats{};
                    std::uint16_t characterPointsRemaining = 0;
                    std::uint16_t level = 1;
                    std::uint64_t experience = 0;
                    std::int32_t maximumHitPoints = 50;
                    std::int32_t hitPoints = 50;
                    std::uint16_t maximumMana = 0;
                    std::int16_t currentMana = 0;
                    std::uint8_t statlineMode = 2;
                    std::uint8_t roomDescriptionMode = 1;
                    std::int32_t map = 1;
                    std::int32_t room = 2140;
                    std::int32_t copper = 0;
                    std::vector<std::int32_t> inventory;
                    std::vector<std::int32_t> wornItems;
                    std::int32_t weapon = 0;
                    std::string customStatline;
                    // Creation answer to WCCTEXT messages 1-2: -1 not asked, 0 no, 1 lawful.
                    std::int8_t lawfulChoice = -1;
            };

            struct StatEditorSession
            {
                    PlayerRecord draft{}; // a new character's record while it is being created
                    std::unique_ptr<StatEditorForm> form;
            };

            struct Session
            {
                    std::uint32_t id = 0;
                    int nativeSlot = 0;
                    LoginState state = LoginState::account;
                    std::string account;
                    std::string output;
                    std::string helpPageRemainder;
                    std::string helpPagePrompt;
                    std::string helpPageAbortText;
                    int helpPageRows = 0;
                    std::shared_ptr<CharacterProfile> character;
                    PlayerRecord menuPlayer{}; // Stable native zero record after final death.
                    bool nativeMenuFlow = false;
                    // The native main menu was shown after login (character.show_main_menu).
                    bool loginMainMenu = false;
                    // The player quit to the main menu; E reloads the saved character first.
                    bool reloadOnEnter = false;
                    // The host authenticated the account (wccmmud_connect_account): no account prompt, and leaving
                    // character creation closes the session.
                    bool hostAccount = false;
                    // The Worldgroup User-ID as the caller typed it (account is its lower-case key).
                    std::string hostUserId;
                    // Sex recorded by the host at signup ('M' or 'F'), or 0 to ask during character creation.
                    std::uint8_t hostAccountSex = 0;
                    // The Worldgroup form editor while the character editor is open.
                    std::shared_ptr<StatEditorSession> statEditor;
                    bool fighting = false;
                    AttackCommandState attack;
                    bool resting = false;
                    std::unordered_set<std::string> testKeys;
                    PlayerCommandState commandState;
                    int inputTrigger = 0;
                    CharacterInputEntry byteInput;
                    std::deque<std::uint8_t> byteQueue;
                    std::string byteHostInput;
                    std::vector<std::string> playerAccountsForValidation;
            };

            void handleLogin(Session &session, const std::string &line);
            void beginCharacterCreation(Session &session);
            bool submitLineLocked(Session &session, std::string line);
            bool openSession(std::uint32_t sessionId, const std::string *hostAccount, std::uint8_t accountSex);
            void processCharacterBytes(Session &session);
            void releaseCharacterBytes(Session &session);
            void handleCommand(Session &session, const std::string &line, bool pending = false);
            void handleTestCommand(Session &session, const std::string &line);

            PlayerCommandHost commandHost(Session &sender)
            {
                return commandHost(&sender);
            }

            PlayerCommandHost commandHost(Session *sender = nullptr, bool preserveSenderNative = false);
            void beginGamePolling(Session &session);
            void loadLoginCharacter(Session &session);
            void leaveRealm(Session &session);
            void restoreSavedCharacter(Session &session);
            void enterRealmAfterLogin(Session &session);
            void beginNameValidation(Session &session);
            void rebuildSharedUserIndex(Session &session, std::string &pendingOutput);
            void announceRealmEntry(Session &session, std::string_view name, std::string &pendingOutput);
            void pollNameValidation(Session &session);
            void saveValidatedPlayer(Session &session, std::string &pendingOutput);
            void applyBackgroundPlayers();
            BackgroundHostServices backgroundServices();
            void pollGameSessions();
            void dispatchModuleTask(ModuleScheduledTask task, KickCallback self);
            void rebuildRankings();
            void saveInitialCharacterPointsScratch(int user, std::uint16_t points);
            void saveRuntimeState(bool flushBuffers = true);
            void finishFinalReroll(Session &session);
            void finishPendingFinalRerolls();
            bool handleSocial(Session &session, int command, const std::string &line);
            void syncNative(Session &session);
            void applyNative(Session &session);
            void finishCharacterCreation(Session &session);
            void openStatEditor(Session &session, bool creating);
            void handleStatEditor(Session &session, const std::string &line);
            void feedStatEditor(Session &session, std::string_view bytes);
            void finishCreationEditor(Session &session, bool save, const StatEditorForm::Answers &answers);
            void abandonCreationEditor(Session &session, std::string_view message);
            void showRaceMenu(Session &session);
            void showClassMenu(Session &session);
            void openCreationStatEditor(Session &session);
            void showRoom(Session &session);
            void appendPrompt(Session &session);
            void releaseHelpPage(Session &session);
            void stageHelpPage(Session &session, std::size_t outputStart);

            static StatusCharacterView makeStatusView(const CharacterProfile &character);

            static std::string trim(std::string value);
            static std::string lowercase(std::string value);
            static bool matches(const std::string &query, const std::string &value);
            static std::pair<std::string, std::string> splitCommand(const std::string &line);

            DatStore data_;
            std::unique_ptr<WorldRuntime> world_;
            std::unique_ptr<StartupUpdateSession> updateSession_;
            bool liveCleanPreload_ = false;
            bool updateCompletedPendingCheckpoint_ = false;
            std::unique_ptr<ModuleClock> moduleClock_;
            ModuleSchedulerIntervals moduleIntervals_{};
            std::int32_t backgroundSaveDelay_ =
                60; // DLL pre-option value; initialize loads the host's SECBUFF translation.
            std::unique_ptr<PlayerStore> playerStore_;
            std::filesystem::path playerStateDirectory_;
            std::filesystem::path recoveryMarkerPath_;
            TopTenList rankings_;
            GangInvitationList gangInvitations_;
            NameValidationState nameValidation_;
            std::uint8_t nameValidationWaitPhase_ = 0; // Shared across validating users.
            mutable std::mutex mutex_;
            std::unordered_map<std::uint32_t, Session> sessions_;
            FixedBufferPool256 byteBufferPool_;
            std::unordered_map<std::string, std::shared_ptr<CharacterProfile>> characters_;
            // Shared native combat state is indexed by stable WG terminal slot.
            AutocombatState nativeCombat_{1};
            // ptrblok owns a record for every allocated terminal, including vacant
            // ones. Keep these host-only records stable across commandHost calls.
            std::vector<std::unique_ptr<PlayerRecord>> vacantPlayerSlots_;
            int nativeCurrentUser_ = 0; // Shared WG usrnum view, including nested callbacks.
            BackgroundHostState nativeBackgroundHost_;
            // Shared medium/slow print buffer; native sends/clears own its lifetime.
            std::string worldTickOutput_;
            WorldgroupRandom random_{};
            std::uint64_t stateSaveAccumulator_ = 0;
            bool initialized_ = false;
            bool testCommandsEnabled_ = false;
            wccmmud_terminal_control_handler terminalControl_ = nullptr;
            void *terminalControlContext_ = nullptr;
            WccmmudMailService mailService_{};
            std::string mailServerNumber_;
            std::optional<std::string> mailCopyRecipient_;
    };

} // namespace wccmmud::runtime
