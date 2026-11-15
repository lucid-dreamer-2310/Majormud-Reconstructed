#pragma once

#include "native_scalar.hpp"

#include "character_methods.hpp"
#include "ini_settings_methods.hpp"
#include "session_entry_methods.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    // Semantic globals. Adapters must share these values (and IniSettings) with
    // the delegated native methods; these are not a packed memory overlay.
    struct SysopCommandState
    {
            std::uint8_t extendedDiagnostics = 0;      // 004790d4
            std::uint8_t remoteHostEnabled = 0;        // 004790d6
            std::uint8_t arenaNormalMode = 0;          // 004790e8
            std::int32_t runtimeMode = 0;              // 00479154
            std::uint8_t demoMode = 0;                 // 00479638
            std::int32_t normalCredits = 0;            // 00482c84
            std::int32_t exemptCredits = 0;            // 00482c88
            std::int32_t exemptFreeTime = 0;           // 00482c8c
            std::int32_t monsterGenerationSeconds = 0; // 00482ca8
            std::int32_t deathSetting = 0;             // 00482cf0
            std::uint32_t silvermereRoom = 0;          // 00482cfc
            std::int32_t regenerationMinutes = 0;      // 00482d0c
            std::int32_t licensedUserLimit = 0;        // 00482d34
            std::int32_t maximumUsers = 0;             // 00482d38
            std::int32_t initRate = 0;                 // 00482d7c
            std::int32_t pollRate = 0;                 // 00482d80
            std::uint8_t lightningAnyAlignment = 0;    // 00482d99
            std::int32_t attackDiagnosticAt4877E0 = 0;
            std::int32_t attackDiagnosticAt4877E4 = 0;
            std::uint8_t maximumColourCategory = 0x0e; // low byte of 0048f300
            std::int32_t diagnosticGate = 0;           // 004906d8; compares to 0x4e
    };

    struct SysopCommandScratch
    {
            NativeScalar<std::uint32_t> flagsAt00 = 0; // per-user 00479104, native stride 0xc0
            NativeScalar<std::int32_t> reportPositionAt04 = 0;
            NativeScalar<std::int32_t> reportTargetAt08 = 0;
            const char *characterInfoAtA4 = nullptr;
    };

    class SysopCommandRuntime : public RoomBroadcast
    {
        public:
            virtual int argumentCount() const = 0;
            // Preserve WGServer argument-pointer behavior, including stale/missing
            // argument slots used by SPEAK and VALUES. Do not silently add bounds gates.
            virtual char *argument(int index) = 0;
            virtual const char *input() const = 0;
            virtual const char *turnNumber() const = 0;
            virtual int terminalCount() const = 0;
            virtual SessionEntryAccess &access(int user) = 0;
            virtual SysopCommandScratch &scratch(int user) = 0;
            virtual std::int16_t sameas(const char *first, const char *second) = 0;
            virtual std::int16_t sameto(const char *first, const char *second) = 0;
            virtual std::int32_t decimalLong(const char *text) = 0; // native 32-bit atol
            virtual bool hasKey(const char *key) = 0;
            virtual void restoreInput() = 0;                                        // rstrin
            virtual void parseInput() = 0;                                          // parsin
            virtual void logText(std::string_view value) = 0;                       // MMLog, exact formatted bytes
            virtual void hostNotice(const char *title, std::string_view value) = 0; // shocst
            virtual int findTextVariable(const char *name) = 0;
            virtual bool textVariableHasCallback(int index) = 0;
            virtual const char *callTextVariable(int index) = 0;

            virtual PlayerRecord *player(int user) = 0;
            virtual GangRecord *gang(const char *name) = 0;
            virtual ItemRecord *item(std::uint32_t number) = 0;
            virtual ItemRecord *itemFromName(const char *name, int scope, std::int32_t *ambiguous) = 0;
            virtual SpellRecord *spellFromName(const char *name) = 0;
            virtual int userNumber(const char *name, std::uint8_t flag) = 0;
            virtual std::uint8_t userInGame(int user) = 0; // 0046b93c, AL
            virtual std::uint8_t findUserName(const char *name) = 0;
            virtual void rebuildUserIndex() = 0; // 0046b9f7
            virtual std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t group,
                                                  std::uint32_t monster, std::uint32_t minimum, std::uint32_t maximum,
                                                  int sourceUser, std::uint8_t sourceFlag, bool bypassLimits) = 0;
            virtual void dumpMonsterNumberUsage() = 0; // 00429e4a
            virtual void dumpMonsterRecords() = 0;     // 00432630
            virtual void scheduleRoomRecovery(std::uint32_t room, std::uint32_t map,
                                              bool wholeArea) = 0; // 0046bc13
            virtual void restructureExperience(PlayerRecord *player) = 0;
            virtual void clearStatistics() = 0;
            virtual void displayBufferStatistics() = 0;
            virtual void saveBuffers(std::int32_t amount) = 0;
            virtual void reloadIniSettings() = 0; // 004769e5; updates supplied IniSettings
            virtual void closeMainLog() = 0;      // 00476daa
            virtual void reopenMainLog() = 0;     // 00476d84
            virtual void reinitializeBuffers(std::int32_t rate, std::uint8_t recover) = 0;
            virtual void addSpellToSpellbook(int user, std::uint32_t spell) = 0;
            virtual void addItemToInventory(int user, int flag, std::int16_t uses, ItemRecord *item) = 0;
            virtual void stopFollowing(int user, int followedUser) = 0;
            virtual void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map,
                                       std::uint8_t skipEntryEffects) = 0; // 00416ae6
            virtual std::uint8_t insideAutocombat(int user) = 0;
            virtual std::uint8_t beingAttacked(int user) = 0;
            virtual std::uint8_t inRetaliation(int user) = 0;
            virtual std::uint8_t addonEnabled(std::int32_t number) = 0; // 00416e53
            virtual const char *addonName(std::int32_t number) = 0;     // 004175d9
            virtual std::uint8_t legalLevel(std::int32_t score) = 0;
            virtual std::int32_t random(std::int32_t lower, std::int32_t upper) = 0;
            virtual void knockPlayerDown(int user, PlayerRecord *player) = 0; // 0043c91d
            virtual void displayAttackValues(int user) = 0;
            virtual void displayRoomStats(std::uint32_t room, std::uint32_t map, int user) = 0;
            virtual void showStatus(int user) = 0;
            virtual void tellGame(int excludedUser, std::uint32_t blockedFlags, std::uint8_t prompt,
                                  std::uint8_t audience) = 0;
            virtual std::uint8_t anyUserInArena() = 0; // 004626a9
            virtual void displayInventory(int user) = 0;
            virtual void displayProfile(int user) = 0;
            virtual void displayUserSpells(int user, std::int32_t ability) = 0;
            virtual void displayAbilities(int user) = 0; // 0043cf83
            virtual void btuxnf(int user, int argument2, int argument3, int argument4, const char *prompt) = 0;
            virtual void executeJailText(int user) = 0; // 0046cd17, text block 1510
            virtual void prfPrompt(int user) = 0;
            virtual void repairLegacyAbilities(PlayerRecord *player) = 0; // 00414d23
            virtual void showCurrentEmulations() = 0;
            virtual void startEmulation(int user) = 0;
            virtual void stopEmulation(int user) = 0;
            virtual void listItems() = 0;
            virtual void listKnownMonsters() = 0;
            virtual void listNewLimitedItems() = 0;
            virtual void listLimitedItems() = 0;
            virtual void listActiveMonsters(std::uint32_t start, std::uint32_t count) = 0;
            virtual void listSpells() = 0;
            virtual void scanUsers(std::uint8_t mode) = 0;
            virtual void displayLongText(std::int32_t number, int argument2) = 0;
            virtual void displayRestocking(std::uint32_t map) = 0;
            virtual void displayGangMembers(const char *name, int user) = 0;
            virtual void displaySysopUserReport(int user, int flags, const char *filter) = 0;
            virtual void printMap(std::uint32_t room, std::uint32_t map, const char *file, std::uint8_t flag,
                                  std::uint8_t width, std::uint8_t height) = 0;
            virtual void removeLogicalFromUser(ItemRecord *item, PlayerRecord *player) = 0;
            virtual void unequipItemAbilities(int user, PlayerRecord *player, ItemRecord *item) = 0;
            virtual void addExperience(int user, std::uint32_t amount, std::uint8_t flag) = 0;
            virtual void calculateSecondaryStats(int user, int flag) = 0;
    };

    // 004626f9. Full EAX is 0 (unrecognized/unauthorized), 1 (handled), or 2
    // (report continuation). This dispatcher remains a draft, not an integrated
    // WGServer implementation; all callback contracts above require native parity.
    std::uint32_t cmd_sysop(PlayerRecord *player, SysopCommandState &state, IniSettings &ini,
                            SysopCommandRuntime &runtime);

} // namespace wccmmud
