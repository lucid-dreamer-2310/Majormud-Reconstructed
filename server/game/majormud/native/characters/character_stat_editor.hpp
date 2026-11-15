#pragma once

#include "character_methods.hpp"
#include "name_validation_polling.hpp"
#include "sysop_bulletin.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace wccmmud
{

    struct CharacterStatRange
    {
            const char *label;
            std::int16_t minimum;
            std::int16_t maximum;
            std::uint16_t current;
    };

    struct CharacterStatForm
    {
            std::string fields; // NUL-separated FSD name=value pairs
            std::array<CharacterStatRange, 6> stats;
            std::int16_t availablePoints;
            bool expandedTerminal;
    };

    // 004049aa..004049da (exclusive end). The original repairs saved appearance ordinals
    // before using them as indexes and leaves the clamped bytes in the player row.
    void clamp_character_appearance(PlayerRecord &player) noexcept;

    class CharacterStatEditorRuntime : public HostControlOutput
    {
        public:
            virtual PlayerRecord *playerForEdit(int user) = 0;
            virtual const RaceRecord *raceData(std::uint16_t number) = 0;
            virtual const ClassRecord *classData(std::uint16_t number) = 0;
            virtual bool hostUserAndTemporaryBufferReady() const = 0;
            virtual bool temporaryBufferReady() const = 0;
            virtual bool formDataAndTemporaryBufferReady() const = 0;
            virtual bool formControlReady() const = 0;
            virtual bool expandedTerminalSupported() const = 0;
            virtual std::string hairLengthName(std::uint8_t index) const = 0;
            virtual std::string hairColorName(std::uint8_t index) const = 0;
            virtual std::string eyeColorName(std::uint8_t index) const = 0;
            virtual void pushRaceMessageBank() = 0;
            virtual void pushClassMessageBank() = 0;
            virtual void restoreMessageBank() = 0;
            virtual void openStatForm(int rows, bool expanded) = 0;
            virtual void saveInitialCharacterPoints(int user, std::int16_t points) = 0;
            virtual void applyFormFields(const std::string &nulSeparatedFields) = 0;
            virtual void refreshFormBackground() = 0;
            virtual void markFormFieldReadOnly(std::size_t controlOffset) = 0;
            virtual void startStatFormCallbacks() = 0; // ljnvfy and ljndun
            // FUN_004034cc (display_remaining_character_points) with the points already used.
            virtual void showCharacterPointStatus(const PlayerRecord &player, std::uint32_t pointsUsed) = 0;
            virtual void stopPolling(int user) = 0;
    };

    // 0040487d. `creating` controls the LOCALNAME field's editability.
    void edit_character_stats(bool creating, CharacterStatEditorRuntime &runtime);

    class CharacterStatValidationRuntime : public BufferedGameOutput, public PlayerRecords, public RaceRecords
    {
        public:
            // fsdxan returns the current text for a named field in the active form.
            virtual const char *formFieldValue(const char *name) = 0;
            virtual void removeWhitespace(char *text) = 0;
            virtual void setFormError(std::string_view text) = 0;
            virtual std::int32_t validateAdditionalField(int field, char *text) = 0;
            virtual bool blankLastNameAllowed() const = 0; // DLL byte 004906d0
            virtual HostDisplayCapabilities displayCapabilities() const = 0;
            // Verified child FUN_004034cc, reached through this default virtual so a check can record it.
            virtual void showRemainingCharacterPoints(const PlayerRecord &player, std::uint32_t pointsUsed);
    };

    // 00403574 / exported `ljnvfy`. Returns -3 when this callback rejects a field;
    // every accepted or unrelated field is passed to the host's vfyadn callback.
    std::int32_t validate_character_stat_field(int field, char *text, CharacterStatValidationRuntime &runtime);

    class CharacterStatDoneRuntime : public HostControlOutput, public PlayerRecords, public RaceRecords
    {
        public:
            virtual int terminalCount() const = 0;
            virtual bool isActiveGameUser(int user) = 0;
            virtual int maximumConcurrentGameUsers() const = 0;
            virtual void selectGameMessageBank() = 0;
            virtual void resetMessageBank() = 0;
            virtual void switchHostTerminal(int user, int mode) = 0; // btutsw
            virtual void setHostModuleToGame(int user) = 0;
            virtual void setHostSubstate(int user, std::uint32_t substate) = 0;
            virtual std::uint32_t hostSubstate(int user) const = 0;
            virtual const char *formFieldText(int field) = 0;     // fsdnan
            virtual std::uint8_t formFieldOrdinal(int field) = 0; // fsdord
            virtual bool editingExistingCharacter() const = 0;    // FSD flag 0x80
            virtual bool blankLastNameAllowed() const = 0;        // DLL byte 004906d0
            virtual const char *skipWhitespace(const char *text) = 0;
            virtual void removeWhitespace(char *text) = 0;
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *text) = 0;
            virtual void clearPlayer(int user) = 0;
            virtual void showMenu(int user) = 0;
            virtual bool hasPersistentCharacterKey() = 0; // haskey(00482dac)
            virtual void calculateSecondaryStats(int user, std::uint8_t mode) = 0;
            virtual void savePlayer(int user) = 0;
            virtual void showStatus(int user) = 0;
            virtual bool hostUserIsHidden(int user) const = 0;
            virtual void tellGame(int excludedUser, std::int32_t argument2, std::uint8_t argument3,
                                  std::uint8_t argument4) = 0;
            virtual void enterFullscreenHostMode(int user) = 0;
            virtual std::uint16_t today() = 0;
            virtual void appendPrompt(int user) = 0;
            // Exact native call: btuxnf(user, 0, 0x13).
            virtual void restoreHostInputFunction(int user) = 0;
            virtual void beginNameValidationPolling(int user) = 0;
            virtual void beginGameUserPolling(int user) = 0;
            virtual void rebuildActiveUserList() = 0;
            virtual void internalError(std::string_view message, std::int32_t argument) = 0;
    };

    // 00403e76 / exported `ljndun`. A nonzero result commits the form; zero
    // follows the native cancel/re-entry path.
    void finish_character_stat_editor(std::int16_t result, NameValidationState &validationState,
                                      CharacterStatDoneRuntime &runtime);

} // namespace wccmmud
