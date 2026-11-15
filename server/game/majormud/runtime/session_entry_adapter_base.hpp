#pragma once
#include "session_entry_methods.hpp"
#include <stdexcept>

namespace wccmmud::runtime
{
    // Fail explicitly for session states outside the adapter's declared scope.
    // Derived adapters bind a bounded subset of the existing native dispatcher.
    class UnsupportedSessionEntryAdapter : public SessionEntryRuntime
    {
        public:
            SessionEntryHostUser &currentHostUser() override
            {
                throw std::logic_error("Unconnected session operation: currentHostUser");
            }

            SessionEntryHostUser &hostUser(int user) override
            {
                throw std::logic_error("Unconnected session operation: hostUser");
            }

            SessionEntryAccess &access(int user) override
            {
                throw std::logic_error("Unconnected session operation: access");
            }

            SessionEntryScratch &scratch(int user) override
            {
                throw std::logic_error("Unconnected session operation: scratch");
            }

            int argumentCount() const override
            {
                throw std::logic_error("Unconnected session operation: argumentCount");
            }

            char *argument(int index) override
            {
                throw std::logic_error("Unconnected session operation: argument");
            }

            const char *input() const override
            {
                throw std::logic_error("Unconnected session operation: input");
            }

            const char *currentAccount() const override
            {
                throw std::logic_error("Unconnected session operation: currentAccount");
            }

            std::uint8_t accountFlagsAtD0() const override
            {
                throw std::logic_error("Unconnected session operation: accountFlagsAtD0");
            }

            int upperByte(std::uint8_t byte) override
            {
                throw std::logic_error("Unconnected session operation: upperByte");
            }

            std::uint8_t characterType(std::uint8_t byte) override
            {
                throw std::logic_error("Unconnected session operation: characterType");
            }

            std::int32_t decimalLong(const char *text) override
            {
                throw std::logic_error("Unconnected session operation: decimalLong");
            }

            std::int16_t sameas(const char *first, const char *second) override
            {
                throw std::logic_error("Unconnected session operation: sameas");
            }

            void removeWhitespace(char *text) override
            {
                throw std::logic_error("Unconnected session operation: removeWhitespace");
            }

            void restoreInput() override
            {
                throw std::logic_error("Unconnected session operation: restoreInput");
            }

            void restoreInputTransfer() override
            {
                throw std::logic_error("Unconnected session operation: restoreInputTransfer");
            }

            void injectCarriageReturn() override
            {
                throw std::logic_error("Unconnected session operation: injectCarriageReturn");
            }

            void enableEcho() override
            {
                throw std::logic_error("Unconnected session operation: enableEcho");
            }

            void diagnosticDisplay(std::int32_t value) override
            {
                throw std::logic_error("Unconnected session operation: diagnosticDisplay");
            }

            bool invalidGlobal() override
            {
                throw std::logic_error("Unconnected session operation: invalidGlobal");
            }

            int globalHandlerCount() const override
            {
                throw std::logic_error("Unconnected session operation: globalHandlerCount");
            }

            std::int32_t callGlobalHandler(int index) override
            {
                throw std::logic_error("Unconnected session operation: callGlobalHandler");
            }

            void beginPolling(int user, SessionEntryPolling callback) override
            {
                throw std::logic_error("Unconnected session operation: beginPolling");
            }

            void stopPolling(int user) override
            {
                throw std::logic_error("Unconnected session operation: stopPolling");
            }

            void selectMessageBank(std::uintptr_t bank) override
            {
                throw std::logic_error("Unconnected session operation: selectMessageBank");
            }

            void resetMessageBank() override
            {
                throw std::logic_error("Unconnected session operation: resetMessageBank");
            }

            void appendMessage(std::int32_t number) override
            {
                throw std::logic_error("Unconnected session operation: appendMessage");
            }

            bool hasKey(const char *key) override
            {
                throw std::logic_error("Unconnected session operation: hasKey");
            }

            bool inactiveKeyGate() override
            {
                throw std::logic_error("Unconnected session operation: inactiveKeyGate");
            }

            void btuxnf(int user, int argument2, int handler) override
            {
                throw std::logic_error("Unconnected session operation: btuxnf");
            }

            void btuxnf(int user, int argument2, int handler, int argument4, const char *prompt) override
            {
                throw std::logic_error("Unconnected session operation: btuxnf");
            }

            void btutsw(int user, int value) override
            {
                throw std::logic_error("Unconnected session operation: btutsw");
            }

            void btumil(int user, int value) override
            {
                throw std::logic_error("Unconnected session operation: btumil");
            }

            void clearAutocombatInfo(int user) override
            {
                throw std::logic_error("Unconnected session operation: clearAutocombatInfo");
            }

            void savePlayer(int user) override
            {
                throw std::logic_error("Unconnected session operation: savePlayer");
            }

            void clearPlayer(int user) override
            {
                throw std::logic_error("Unconnected session operation: clearPlayer");
            }

            char *acquireTextBuffer() override
            {
                throw std::logic_error("Unconnected session operation: acquireTextBuffer");
            }

            void releaseTextBuffer(char *buffer) override
            {
                throw std::logic_error("Unconnected session operation: releaseTextBuffer");
            }

            void mainMenu(int user) override
            {
                throw std::logic_error("Unconnected session operation: mainMenu");
            }

            std::uint32_t executeInput(bool pending) override
            {
                throw std::logic_error("Unconnected session operation: executeInput");
            }

            void editIniFile() override
            {
                throw std::logic_error("Unconnected session operation: editIniFile");
            }

            void editSysopBulletin() override
            {
                throw std::logic_error("Unconnected session operation: editSysopBulletin");
            }

            void listAddonCodes() override
            {
                throw std::logic_error("Unconnected session operation: listAddonCodes");
            }

            void beginUserXref() override
            {
                throw std::logic_error("Unconnected session operation: beginUserXref");
            }

            void beginUserItemXref() override
            {
                throw std::logic_error("Unconnected session operation: beginUserItemXref");
            }

            void clearUserItemXrefStatus() override
            {
                throw std::logic_error("Unconnected session operation: clearUserItemXrefStatus");
            }

            void listFileWithReleaseNoteCallback(const char *filename) override
            {
                throw std::logic_error("Unconnected session operation: listFileWithReleaseNoteCallback");
            }

            bool beginClearingPermanentInfo() override
            {
                throw std::logic_error("Unconnected session operation: beginClearingPermanentInfo");
            }

            bool beginClearingEvilPoints() override
            {
                throw std::logic_error("Unconnected session operation: beginClearingEvilPoints");
            }

            bool beginUpdating(const char *filename) override
            {
                throw std::logic_error("Unconnected session operation: beginUpdating");
            }

            std::uintptr_t openFile(const char *filename, const char *mode) override
            {
                throw std::logic_error("Unconnected session operation: openFile");
            }

            void writeAddonFileLine(std::uintptr_t file, const char *format, std::int32_t addon,
                                    const char *code) override
            {
                throw std::logic_error("Unconnected session operation: writeAddonFileLine");
            }

            void closeFile(std::uintptr_t file) override
            {
                throw std::logic_error("Unconnected session operation: closeFile");
            }

            void clearAddonCommandMap() override
            {
                throw std::logic_error("Unconnected session operation: clearAddonCommandMap");
            }

            PlayerRecord *getPlayer(int user) override
            {
                throw std::logic_error("Unconnected session operation: getPlayer");
            }

            GangRecord *getGang(const char *name) override
            {
                throw std::logic_error("Unconnected session operation: getGang");
            }

            bool parseCommand(std::int32_t &command, const char *text) override
            {
                throw std::logic_error("Unconnected session operation: parseCommand");
            }

            void displayRaceList(bool filtered) override
            {
                throw std::logic_error("Unconnected session operation: displayRaceList");
            }

            void displayClassList(bool filtered) override
            {
                throw std::logic_error("Unconnected session operation: displayClassList");
            }

            void helpText(const char *topic) override
            {
                throw std::logic_error("Unconnected session operation: helpText");
            }

            bool canChangeRace(const char *account) override
            {
                throw std::logic_error("Unconnected session operation: canChangeRace");
            }

            bool oneTimeRaceChange(const char *account, std::int16_t race) override
            {
                throw std::logic_error("Unconnected session operation: oneTimeRaceChange");
            }

            bool oneTimeClassChange(const char *account, std::int16_t profession) override
            {
                throw std::logic_error("Unconnected session operation: oneTimeClassChange");
            }

            bool setPlayerRaceIfValid(int user, std::uint16_t race) override
            {
                throw std::logic_error("Unconnected session operation: setPlayerRaceIfValid");
            }

            bool setPlayerClassIfValid(int user, std::uint16_t profession) override
            {
                throw std::logic_error("Unconnected session operation: setPlayerClassIfValid");
            }

            void rollStats(int user) override
            {
                throw std::logic_error("Unconnected session operation: rollStats");
            }

            void editCharacterStats(bool creation) override
            {
                throw std::logic_error("Unconnected session operation: editCharacterStats");
            }

            void vacationMenu() override
            {
                throw std::logic_error("Unconnected session operation: vacationMenu");
            }

            void vacationInput() override
            {
                throw std::logic_error("Unconnected session operation: vacationInput");
            }

            void cleanupWhenUserLeaves(int user) override
            {
                throw std::logic_error("Unconnected session operation: cleanupWhenUserLeaves");
            }

            void restoreFullscreenHost(int user) override
            {
                throw std::logic_error("Unconnected session operation: restoreFullscreenHost");
            }

            std::int16_t databaseVersionMismatch() override
            {
                throw std::logic_error("Unconnected session operation: databaseVersionMismatch");
            }

            void automaticUpdatePolling() override
            {
                throw std::logic_error("Unconnected session operation: automaticUpdatePolling");
            }

            int terminalCount() const override
            {
                throw std::logic_error("Unconnected session operation: terminalCount");
            }

            bool isActiveGameUser(int user) override
            {
                throw std::logic_error("Unconnected session operation: isActiveGameUser");
            }

            std::uint8_t currentChannelIdentityByte() const override
            {
                throw std::logic_error("Unconnected session operation: currentChannelIdentityByte");
            }

            bool remotePlayAllowed(int user) override
            {
                throw std::logic_error("Unconnected session operation: remotePlayAllowed");
            }

            bool testCredits(int user, std::int32_t cost, int mode) override
            {
                throw std::logic_error("Unconnected session operation: testCredits");
            }

            std::int32_t loadPlayer(int user) override
            {
                throw std::logic_error("Unconnected session operation: loadPlayer");
            }

            void createPlayer(int user) override
            {
                throw std::logic_error("Unconnected session operation: createPlayer");
            }

            void setupFullscreenHost(int user) override
            {
                throw std::logic_error("Unconnected session operation: setupFullscreenHost");
            }

            void displayRecoveryModeStatus() override
            {
                throw std::logic_error("Unconnected session operation: displayRecoveryModeStatus");
            }

            void displaySysopBulletin() override
            {
                throw std::logic_error("Unconnected session operation: displaySysopBulletin");
            }

            void displayRoomDescription(int user, std::uint8_t mode, bool force, int excludedMonster) override
            {
                throw std::logic_error("Unconnected session operation: displayRoomDescription");
            }

            void prompt(int user) override
            {
                throw std::logic_error("Unconnected session operation: prompt");
            }

            const char *playerName(int user) override
            {
                throw std::logic_error("Unconnected session operation: playerName");
            }

            void tellGame(int excludedUser, int mode, std::uint8_t option, std::uint8_t mask) override
            {
                throw std::logic_error("Unconnected session operation: tellGame");
            }

            void checkKillUser(PlayerRecord *player, int user) override
            {
                throw std::logic_error("Unconnected session operation: checkKillUser");
            }

            void rebuildActiveUserOrder() override
            {
                throw std::logic_error("Unconnected session operation: rebuildActiveUserOrder");
            }

            void internalError(const char *message, int value) override
            {
                throw std::logic_error("Unconnected session operation: internalError");
            }

            void displayTopGangs(int count) override
            {
                throw std::logic_error("Unconnected session operation: displayTopGangs");
            }

            void displayOnlyTopTen() override
            {
                throw std::logic_error("Unconnected session operation: displayOnlyTopTen");
            }

            void displayScanOfUsers(bool flag) override
            {
                throw std::logic_error("Unconnected session operation: displayScanOfUsers");
            }

            bool dispatchAddonCommand() override
            {
                throw std::logic_error("Unconnected session operation: dispatchAddonCommand");
            }

            std::int32_t commitSuicide(int user) override
            {
                throw std::logic_error("Unconnected session operation: commitSuicide");
            }

            void tellGang(const char *name, int excludedUser) override
            {
                throw std::logic_error("Unconnected session operation: tellGang");
            }

            void removeFromGang(int user, const char *name) override
            {
                throw std::logic_error("Unconnected session operation: removeFromGang");
            }
    };
} // namespace wccmmud::runtime
