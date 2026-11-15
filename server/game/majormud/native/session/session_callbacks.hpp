#pragma once

#include "command_methods.hpp"
#include "buffer_lifecycle.hpp"
#include "game_methods.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace wccmmud
{

    struct FinalizationState
    {
            bool automaticUpdateOpen = false;             // native 0048be18
            std::array<std::uintptr_t, 2> messageFiles{}; // native 00479108/10
            std::array<std::uintptr_t, 15> databases{};   // native 00479114..4c
            bool recoveryIncomplete = false;              // native 00482134
            bool offlineRecoveryRequired = false;         // native 00482135
    };

    class FinalizationRuntime : public BufferLifecycleRuntime
    {
        public:
            virtual void closeUpdateDatabase() = 0;
            virtual void closeMessageFile(std::uintptr_t handle) = 0;
            virtual void closeDatabase(std::uintptr_t handle) = 0;
            virtual bool fileExists(std::string_view path) const = 0;
            virtual void removeFile(std::string_view path) = 0;
            virtual void closeMudLog() = 0;
    };

    void ljngame_finrou(const FinalizationState &state, const BufferAllocationState &buffers,
                        FinalizationRuntime &runtime);

    struct DiagnosticDisplayState
    {
            std::uint8_t spinnerFrame = 0;  // DLL 00479664
            std::int32_t previousValue = 0; // DLL 004790fc
    };

    class DiagnosticDisplayRuntime
    {
        public:
            virtual ~DiagnosticDisplayRuntime() = default;
            virtual bool diagnosticDisplayEnabled() const = 0;
            virtual int currentUser() const = 0;
            virtual std::pair<int, int> cursorPosition() const = 0;
            virtual void writeAt(int column, int row, std::string_view text) = 0;
            virtual void locate(int column, int row) = 0;
    };

    // Recovered semantic name for FUN_0040af71.
    void update_diagnostic_display(std::int32_t value, DiagnosticDisplayState &state,
                                   DiagnosticDisplayRuntime &runtime);

    class LogoutRuntime : public DiagnosticDisplayRuntime
    {
        public:
            virtual void clearForgetList(int user) = 0;
            virtual void cleanupWhenUserLeaves(int user) = 0;
            virtual void savePlayer(int user) = 0;
            virtual void clearPlayer(int user) = 0;
            virtual void setRuntimeState(int user, std::uint8_t state) = 0;
    };

    bool ljngame_lofrou(DiagnosticDisplayState &display, LogoutRuntime &runtime);

    class OfflineDeletionRuntime
    {
        public:
            virtual ~OfflineDeletionRuntime() = default;
            virtual bool offlineUserDatabaseAvailable() const = 0;
            virtual void log(std::string_view text) = 0;
            virtual void deleteOfflineMudUser(const char *name) = 0;
    };

    void ljngame_dlarou(const char *name, OfflineDeletionRuntime &runtime);

    class OfflineMudUserDeletionRuntime : public TextPrimitives
    {
        public:
            virtual void deleteEvilPoints(const char *account) = 0;
            virtual void deleteUserBankbooks(const char *account) = 0;
            virtual bool loadOfflinePlayer(const char *account, PlayerRecord &player) = 0;
            virtual void removeInventoryItem(std::uint32_t item, PlayerRecord &player, std::int32_t &removedUses) = 0;
            virtual GangRecord *getGangData(const char *name) = 0;
            virtual void deleteLoadedOfflinePlayer(const char *account, PlayerRecord &player) = 0;
    };

    void delete_offline_mmud_user(const char *account, OfflineMudUserDeletionRuntime &runtime);

    class ReleaseNoteRuntime : public BufferedGameOutput
    {
        public:
            virtual HostUserView &currentUserView() = 0;
            virtual std::int32_t gameModule() const = 0;
            virtual void setInputHandler(int user, int parameter, int handler) = 0;
    };

    void end_release_note_listing(ReleaseNoteRuntime &runtime);

    enum class UserXrefKind
    {
        deletedUsers,
        limitedItems
    };

    struct UserXrefState
    {
            // Views of process-global bytes shared with the scan poll callbacks.
            std::uint8_t &deletionPending;    // DLL 0048BE64
            std::array<char, 29> &activeName; // DLL 0048BE40..0048BE5C
    };

    class UserXrefRuntime : public BufferedGameOutput
    {
        public:
            virtual std::int32_t &currentUserSubstate() = 0;
            virtual void beginPolling(int user, UserXrefKind kind) = 0;
    };

    void begin_user_xref(UserXrefState &state, UserXrefRuntime &runtime);
    void begin_user_item_xref(UserXrefState &state, UserXrefRuntime &runtime);

    class LogonRuntime : public DiagnosticDisplayRuntime, public BufferedGameOutput
    {
        public:
            // One host user number satisfies both inherited runtime interfaces.
            int currentUser() const override = 0;
            virtual void setMessageBank() = 0;
            virtual void resetMessageBank() = 0;
            virtual std::uint8_t hostUserByte3() const = 0;
            virtual void appendMessage(std::uint32_t message, std::string_view argument) = 0;
            virtual std::string_view versionString() const = 0;
            virtual bool tournamentMode() const = 0;
            virtual void clearPlayer(int user) = 0;
            // Clears runtime +0x9c, +0x2c and +0xa0 and sets the user's quota to 100.
            virtual void resetLogonGameState(int user) = 0;
    };

    bool ljngame_lonrou(DiagnosticDisplayState &display, LogonRuntime &runtime);

    class StatusInputRuntime
    {
        public:
            virtual ~StatusInputRuntime() = default;
            virtual int status() const = 0;
            virtual int currentUser() const = 0;
            virtual std::uint32_t hostUserFlags() const = 0;
            virtual void clearHostUserFlags(std::uint32_t mask) = 0;
            virtual void setOutputEcho(int user, bool enabled) = 0;
            virtual std::uint32_t readInput(int user) = 0;
            virtual void setInputLength(std::uint32_t length) = 0;
            virtual void packInput() = 0;
            virtual void parseInput() = 0;
            virtual bool invalidGlobal() = 0;
            virtual void handleInput() = 0;
            virtual void handleCharacterInput(int user) = 0;
            virtual void defaultStatusHandler() = 0;
    };

    void ljngame_stsrou(StatusInputRuntime &runtime);

    class InjectionRuntime : public BufferedGameOutput, public GameSessions, public PlayerRecords
    {
        public:
            virtual int otherUser() const = 0;
            virtual std::uint32_t routeFlags(int user) const = 0;
            virtual void setOutputEcho(int user, bool enabled) = 0;
            virtual void setHostUserFlag(int user, std::uint32_t flag) = 0;
    };

    bool ljngame_injrou(InjectionRuntime &runtime);

} // namespace wccmmud
