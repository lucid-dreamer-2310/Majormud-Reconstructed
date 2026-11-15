#pragma once

#include "command_methods.hpp"
#include "game_records.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    enum class NameValidationTable
    {
        player,
        knownMonster
    };

    struct NameValidationState
    {
            bool capacityErrorReported = false; // native DAT_0047963c
    };

    class NameValidationRuntime : public BufferedGameOutput
    {
        public:
            virtual PlayerRecord *playerForUser(int user) = 0;
            virtual void updateDiagnosticDisplay(int value) = 0;
            virtual void waitCycle() = 0;
            virtual void selectNameTable(NameValidationTable table) = 0;
            virtual void restoreNameTable() = 0;
            virtual bool firstNameRecord() = 0; // dfaStepLock operation 0x21
            virtual bool nameRecordAt(std::uint32_t position, NameValidationTable table) = 0;
            virtual bool nextNameRecord() = 0; // dfaStepLock operation 0x18
            virtual std::uint32_t currentNamePosition() = 0;
            virtual std::string_view currentScannedName(NameValidationTable table) = 0;
            virtual bool sameName(std::string_view left, std::string_view right) = 0;
            virtual std::uint16_t today() = 0;
            virtual void setHostModuleToGame(int user) = 0;
            virtual void setHostSubstate(int user, std::uint32_t value) = 0;
            virtual void stopPolling(int user) = 0;
            virtual void beginGameUserPolling(int user) = 0;
            virtual int terminalCount() const = 0;
            virtual bool isActiveGameUser(int terminal) = 0;
            virtual int maximumConcurrentGameUsers() const = 0;
            virtual bool hostUserIsHidden(int user) const = 0;
            virtual void announceEnteredRealm(int user, std::string_view name) = 0;
            virtual void savePlayer(int user) = 0;
            virtual void enterFullscreenHostMode(int user) = 0;
            virtual void showStatus(int user) = 0;
            virtual void appendPrompt(int user) = 0;
            virtual void rebuildActiveUserList() = 0;
            virtual void internalError(std::string_view message) = 0;
    };

    // 00402d12. Each poll advances one name record, or enters the game at EOF.
    void ljngame_validate_name_polling(NameValidationState &state, NameValidationRuntime &runtime);

} // namespace wccmmud
