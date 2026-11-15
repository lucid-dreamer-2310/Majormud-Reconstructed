#pragma once

#include "native_scalar.hpp"

#include "command_methods.hpp"
#include "game_records.hpp"

#include <cstdint>

namespace wccmmud
{

    // Semantic views: host pointers remain owned by the WGSERVER adapter. Offsets
    // refer to the original 32-bit records, not these C++ object layouts.
    struct SessionEntryHostUser
    {
            std::uint32_t flagsAt00 = 0;
            std::int32_t substateAt1C = 0;
            std::uintptr_t pollingCallbackAt48 = 0;
            std::uint16_t creditRateAt4C = 0;
    };

    struct SessionEntryAccess
    {
            std::uint8_t diagnosticAt00 = 0;
            std::uint8_t sysopAt01 = 0;
            std::uint8_t assistantAt02 = 0;
            std::uint8_t keyAt03 = 0;
            std::uint8_t keyAt04 = 0;
            std::uint8_t runtimeStateAt0C = 0;
    };

    struct SessionEntryScratch
    {
            NativeScalar<std::uint32_t> flagsAt00 = 0; // 00479104, 0xc0-byte native entry
            NativeScalar<std::int32_t> addonNumberAt14 = 0;
            char *inputBufferAt50 = nullptr;
            NativeScalar<std::uint32_t> inputPositionAt54 = 0;
            std::uint8_t byteAt95 = 0;
            char *characterInfoAtA4 = nullptr;
    };

    struct SessionEntryState
    {
            std::uintptr_t moduleMessageBank = 0;          // 00479108
            std::uintptr_t gameMessageBank = 0;            // 0047910c
            std::uint8_t characterInfoEnabled = 0;         // 004790d4
            std::uint8_t remoteHostEnabled = 0;            // 004790d6
            std::uint16_t checkDatabaseVersion = 0;        // 004790ea
            const char *pendingCharacterInfo = nullptr;    // 004790f4, aliases host input
            std::uint8_t userLimitReported = 0;            // 0047963c
            std::int32_t activeUserCount = 0;              // 00479640
            std::uint8_t offlineRecoveryRequired = 0;      // 00482135
            std::int32_t creditConsumption = 0;            // 00482c84
            std::int32_t maximumUsers = 0;                 // 00482d38
            std::uint8_t unpaidLevelLimit = 0;             // 00482d90; MOV CL + zero-extend
            const char *sysopKey = nullptr;                // 00482d9c
            const char *playKey = nullptr;                 // 00482da4
            const char *restrictedKey = nullptr;           // 00482da8
            const char *characterSaveKey = nullptr;        // 00482dac
            const char *unpaidLevelExemptionKey = nullptr; // 00482db0
            const char *creditExemptionKey = nullptr;      // 00482db4
            const char *assistantKey = nullptr;            // 00482db8
            const char *keyAt482DBC = nullptr;
            const char *keyAt482DC0 = nullptr;
            const char *freePlayKey = nullptr;     // 00482dc4
            std::uint8_t askEvilAlignment = 0;     // 00482dcc
            std::uint8_t automaticUpdateOpen = 0;  // 0048be18
            std::int32_t defunctMinutes = 0;       // 0048be1c
            std::int32_t defunctDays = 0;          // 0048be20
            std::int32_t defunctExperience = 0;    // 0048be24
            std::uint8_t vacationEnabled = 0;      // 0048ef10
            std::uint8_t changeClassAfterRace = 0; // 004906c8
            std::uint8_t combatRoomPolicy = 0;     // 004906c9
            std::uint8_t deleteDefunctUser = 0;    // 00499bd0
            std::uint8_t deleteItemUser = 0;       // 00499bd1
    };

    enum class SessionEntryPolling
    {
        user,
        validateName
    };

    class SessionEntryRuntime : public BufferedGameOutput
    {
        public:
            // Views must alias the state used by the delegated native helpers. Even
            // with no arguments, argument(0) must expose the host's empty C string.
            virtual SessionEntryHostUser &currentHostUser() = 0;
            virtual SessionEntryHostUser &hostUser(int user) = 0; // usroff
            virtual SessionEntryAccess &access(int user) = 0;
            virtual SessionEntryScratch &scratch(int user) = 0;
            virtual int argumentCount() const = 0;
            virtual char *argument(int index) = 0;
            virtual const char *input() const = 0;
            virtual const char *currentAccount() const = 0;
            virtual std::uint8_t accountFlagsAtD0() const = 0;
            virtual int upperByte(std::uint8_t byte) = 0;              // original CRT _toupper
            virtual std::uint8_t characterType(std::uint8_t byte) = 0; // __ctype[byte+1]
            virtual std::int32_t decimalLong(const char *text) = 0;    // 32-bit _atol
            virtual std::int16_t sameas(const char *first, const char *second) = 0;
            virtual void removeWhitespace(char *text) = 0;          // rmvwht
            virtual void restoreInput() = 0;                        // rstrin
            virtual void restoreInputTransfer() = 0;                // rstrxf
            virtual void injectCarriageReturn() = 0;                // injacr
            virtual void enableEcho() = 0;                          // echon
            virtual void diagnosticDisplay(std::int32_t value) = 0; // 0040af71
            virtual bool invalidGlobal() = 0;
            virtual int globalHandlerCount() const = 0;
            virtual std::int32_t callGlobalHandler(int index) = 0;
            virtual void beginPolling(int user, SessionEntryPolling callback) = 0;
            virtual void stopPolling(int user) = 0;
            virtual void selectMessageBank(std::uintptr_t bank) = 0;
            virtual void resetMessageBank() = 0;
            virtual void appendMessage(std::int32_t number) = 0; // prfmsg
            virtual bool hasKey(const char *key) = 0;
            virtual bool inactiveKeyGate() = 0; // 004050fd, original returns false
            virtual void btuxnf(int user, int argument2, int handler) = 0;
            virtual void btuxnf(int user, int argument2, int handler, int argument4, const char *prompt) = 0;
            virtual void btutsw(int user, int value) = 0;
            virtual void btumil(int user, int value) = 0;
            virtual void clearAutocombatInfo(int user) = 0;
            virtual void savePlayer(int user) = 0;
            virtual void clearPlayer(int user) = 0;
            virtual char *acquireTextBuffer() = 0;            // 00404f93, 256 native bytes
            virtual void releaseTextBuffer(char *buffer) = 0; // 00404fff
            virtual void mainMenu(int user) = 0;              // prf_menu
            virtual std::uint32_t executeInput(bool pending) = 0;
            virtual void editIniFile() = 0; // 00476cab
            virtual void editSysopBulletin() = 0;
            virtual void listAddonCodes() = 0; // 0040505a
            virtual void beginUserXref() = 0;
            virtual void beginUserItemXref() = 0;
            virtual void clearUserItemXrefStatus() = 0; // 0045fb43
            virtual void listFileWithReleaseNoteCallback(const char *filename) = 0;
            virtual bool beginClearingPermanentInfo() = 0;
            virtual bool beginClearingEvilPoints() = 0;
            virtual bool beginUpdating(const char *filename) = 0;
            virtual std::uintptr_t openFile(const char *filename, const char *mode) = 0;
            virtual void writeAddonFileLine(std::uintptr_t file, const char *format, std::int32_t addon,
                                            const char *code) = 0;
            virtual void closeFile(std::uintptr_t file) = 0;
            virtual void clearAddonCommandMap() = 0; // 0044f32f
            virtual PlayerRecord *getPlayer(int user) = 0;
            virtual GangRecord *getGang(const char *name) = 0;
            virtual bool parseCommand(std::int32_t &command, const char *text) = 0;
            virtual void displayRaceList(bool filtered) = 0;
            virtual void displayClassList(bool filtered) = 0;
            virtual void helpText(const char *topic) = 0;
            virtual bool canChangeRace(const char *account) = 0; // second native arg null
            virtual bool oneTimeRaceChange(const char *account, std::int16_t race) = 0;
            virtual bool oneTimeClassChange(const char *account, std::int16_t profession) = 0;
            virtual bool setPlayerRaceIfValid(int user, std::uint16_t race) = 0;
            virtual bool setPlayerClassIfValid(int user, std::uint16_t profession) = 0;
            virtual void rollStats(int user) = 0;
            virtual void editCharacterStats(bool creation) = 0;
            virtual void vacationMenu() = 0;  // 0046b847
            virtual void vacationInput() = 0; // 0046b894
            virtual void cleanupWhenUserLeaves(int user) = 0;
            virtual void restoreFullscreenHost(int user) = 0;   // 0046e3ed
            virtual std::int16_t databaseVersionMismatch() = 0; // 0046cc40
            virtual void automaticUpdatePolling() = 0;
            virtual int terminalCount() const = 0;
            virtual bool isActiveGameUser(int user) = 0;
            virtual std::uint8_t currentChannelIdentityByte() const = 0;
            virtual bool remotePlayAllowed(int user) = 0; // 0046bec7
            virtual bool testCredits(int user, std::int32_t cost, int mode) = 0;
            virtual std::int32_t loadPlayer(int user) = 0;
            virtual void createPlayer(int user) = 0;
            virtual void setupFullscreenHost(int user) = 0; // 0046e307
            virtual void displayRecoveryModeStatus() = 0;
            virtual void displaySysopBulletin() = 0;
            virtual void displayRoomDescription(int user, std::uint8_t mode, bool force, int excludedMonster) = 0;
            virtual void prompt(int user) = 0;
            virtual const char *playerName(int user) = 0;
            virtual void tellGame(int excludedUser, int mode, std::uint8_t option, std::uint8_t mask) = 0;
            virtual void checkKillUser(PlayerRecord *player, int user) = 0;
            virtual void rebuildActiveUserOrder() = 0;
            virtual void internalError(const char *message, int value) = 0;
            virtual void displayTopGangs(int count) = 0;
            virtual void displayOnlyTopTen() = 0;
            virtual void displayScanOfUsers(bool flag) = 0;
            virtual bool dispatchAddonCommand() = 0; // 00473fcd
            virtual std::int32_t commitSuicide(int user) = 0;
            virtual void tellGang(const char *name, int excludedUser) = 0;
            virtual void removeFromGang(int user, const char *name) = 0;
    };

    // 00405104. Ordinary success sets AX=1 (native upper EAX bits unspecified).
    // This typed API returns 1 for that success and propagates execute_input's full
    // return value. Native malformed-host-buffer/null-player hazards are retained.
    std::uint32_t ljngame_sttrou(SessionEntryState &state, SessionEntryRuntime &runtime);

} // namespace wccmmud
