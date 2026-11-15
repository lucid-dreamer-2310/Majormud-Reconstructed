#include "character_stat_editor.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        void addField(std::string &data, std::string_view key, std::string_view value)
        {
            data.append(key.data(), key.size());
            data.push_back('=');
            data.append(value.data(), value.size());
            data.push_back('\0');
        }

        void addStatFields(std::string &data, std::string_view suffix, const CharacterStatRange &stat)
        {
            addField(data, std::string("BASE_") + std::string(suffix), std::to_string(stat.minimum));
            addField(data, std::string("MAX_") + std::string(suffix), std::to_string(stat.maximum));
            addField(data, std::string("TOT_") + std::string(suffix), std::to_string(stat.current));
        }

        void appendLegacyInstructions(const CharacterStatForm &form, BufferedGameOutput &output)
        {
            // The chart is five prfs.
            output.append("\r\n     M A J O R   M U D\r\n\r\n"
                          "     Character Generator\r\n\r\n"
                          "+-    Point Cost Chart    -+\r\n");
            output.append("|                          |\r\n"
                          "| 1st 10 points: 1 CP each |\r\n"
                          "| 2nd 10 points: 2 CP each |\r\n");
            output.append("| 3rd 10 points: 3 CP each |\r\n"
                          "|     ... and so on ...    |\r\n"
                          "|                          |\r\n");
            output.append("| +10 to base stat:  10 CP |\r\n"
                          "| +20 to base stat:  30 CP |\r\n"
                          "| +30 to base stat:  60 CP |\r\n");
            output.append("| +40 to base stat: 100 CP |\r\n"
                          "| +50 to base stat: 150 CP |\r\n"
                          "+-    ... and so on ...   -+\r\n\r\n");
            for (const auto &stat : form.stats)
            {
                // (sic) 00404ba5..00404c44 pass minimum, '\0', maximum, '\0' to "%d - %d": the second number printed is
                // the
                // '\0', so every line reads "minimum - 0".
                output.append(std::string(stat.label) + " " + std::to_string(stat.minimum) + " - 0\r\n");
            }
            output.append("\r\nYou have " + std::to_string(form.availablePoints) + " CP to distribute.\r\n");
        }

        void leaveFailedEditor(int user, CharacterStatEditorRuntime &runtime)
        {
            runtime.restoreMessageBank();
            send_host_control_0x90(user, runtime);
        }

        constexpr std::int32_t fieldRejected = -3;

        std::uint32_t signedWordBits(std::uint16_t value)
        {
            return static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(value)));
        }

        std::uint32_t parseFormNumber(const char *text)
        {
            // The native callback calls the 32-bit CRT atol directly. The narrowing
            // retains its EAX bit pattern for the unsigned comparisons below.
            return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::atol(text)));
        }

        void uppercaseFirstByte(char *text)
        {
            const auto value = static_cast<unsigned char>(text[0]);
            text[0] = static_cast<char>(std::toupper(value));
        }

        bool alphaOnlyUppercaseCopy(char *copy, CharacterStatValidationRuntime &runtime)
        {
            for (std::size_t index = 0; copy[index] != '\0'; ++index)
            {
                const auto value = static_cast<unsigned char>(copy[index]);
                if (std::isalpha(value) == 0)
                {
                    runtime.setFormError("Only ALPHA characters are allowed in a name!");
                    return false;
                }
                // TODO: fix (native behavior) - the DLL uppercases this temporary
                // copy but never copies it back, so only the original first byte is
                // normalized. Keep that observable behavior in the reconstruction.
                copy[index] = static_cast<char>(std::toupper(value));
            }
            return true;
        }

        struct StatFieldValidation
        {
                int field;
                std::size_t valueIndex;
                const char *label;
                std::uint16_t PlayerRecord::*minimum;
                std::int16_t RaceRecord::*maximum;
        };

        constexpr std::array<StatFieldValidation, 6> statFieldValidations = {
            {{6, 0, "Strength", &PlayerRecord::effectiveStrength, &RaceRecord::maximumStrength},
             {9, 1, "Intellect", &PlayerRecord::effectiveIntellect, &RaceRecord::maximumIntellect},
             {12, 2, "Willpower", &PlayerRecord::effectiveWillpower, &RaceRecord::maximumWillpower},
             {15, 3, "Agility", &PlayerRecord::effectiveAgility, &RaceRecord::maximumAgility},
             {18, 4, "Health", &PlayerRecord::effectiveHealth, &RaceRecord::maximumHealth},
             {21, 5, "Charm", &PlayerRecord::effectiveCharm, &RaceRecord::maximumCharm}}};

        const StatFieldValidation *validationForField(int field)
        {
            const auto found =
                std::find_if(statFieldValidations.begin(), statFieldValidations.end(),
                             [field](const StatFieldValidation &validation) { return validation.field == field; });
            return found == statFieldValidations.end() ? nullptr : &*found;
        }

        std::int32_t rejectStatRange(CharacterStatValidationRuntime &runtime, const char *label, const char *relation,
                                     std::int32_t boundary)
        {
            runtime.setFormError(std::string(label) + " may not be " + relation + " than " + std::to_string(boundary) +
                                 ".");
            return fieldRejected;
        }

        constexpr std::string_view brightWhite = "\x1b[[\x1b[1;37m| \b \b \b \b]";
        constexpr std::string_view brightRed = "\x1b[[\x1b[1;31m| \b \b \b \b]";
        constexpr std::string_view brightCyan = "\x1b[[\x1b[1;36m| \b \b \b \b]";
        constexpr std::string_view erasePrompt = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view sysopPrompt = "\x1b[1;30m[\x1b[0mMAJORMUD\x1b[1;30m]\x1b[0m: ";
        constexpr std::string_view resetWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";

        bool alphaOnly(const char *text)
        {
            for (; *text != '\0'; ++text)
            {
                if (std::isalpha(static_cast<unsigned char>(*text)) == 0)
                {
                    return false;
                }
            }
            return true;
        }

        void returnToMainMenu(int user, CharacterStatDoneRuntime &runtime)
        {
            runtime.showMenu(user);
            runtime.tell_user(user);
            runtime.setHostModuleToGame(user);
            runtime.setHostSubstate(user, 0x38);
        }

        void abandonCharacterCreation(int user, std::string_view message, CharacterStatDoneRuntime &runtime)
        {
            runtime.append(message);
            runtime.clearPlayer(user);
            runtime.setHostModuleToGame(user);
            runtime.setHostSubstate(user, 0x38);
            runtime.resetMessageBank();
        }

        void reportGameFull(int user, NameValidationState &state, CharacterStatDoneRuntime &runtime)
        {
            runtime.append(brightWhite);
            runtime.append("\rWe're sorry, but the game is currently full.\r");
            runtime.append("Please ask your sysop to upgrade his/her user license!\r\r");
            runtime.append(sysopPrompt);
            runtime.append(resetWhite);
            runtime.tell_user(user);
            if (!state.capacityErrorReported)
            {
                state.capacityErrorReported = true;
                runtime.internalError("Too many users", -1);
            }
            runtime.setHostModuleToGame(user);
            runtime.setHostSubstate(user, 0x38);
        }

        // The name comes from FUN_00416c89, which fetches the player record again.
        void announceRealmEntry(int user, const PlayerRecord &, CharacterStatDoneRuntime &runtime)
        {
            runtime.append(erasePrompt);
            const auto *named = runtime.get_player(user);
            runtime.append(std::string(named ? named->name : "(null)") + " just entered the Realm.\r");
            runtime.tellGame(user, 1, 1, 0xff);
        }

        void showSuicidePasswordNotice(int user, CharacterStatDoneRuntime &runtime)
        {
            runtime.append(brightWhite);
            runtime.append("\rTo prevent accidental suicide or reroll, these commands\r");
            runtime.append("have been password protected.  You have not yet entered\r");
            runtime.append("your suicide password, so please do so soon using the\r");
            runtime.append("SET SUICIDE command.\r");
            runtime.tell_user(user);
            runtime.clrprf();
        }

        std::uint32_t formNumber(int field, CharacterStatDoneRuntime &runtime)
        {
            // TODO: fix (native behavior) - fsdnan's result is passed directly to
            // atol. A missing form field can therefore produce a null read.
            return parseFormNumber(runtime.formFieldText(field));
        }

    } // namespace

    void clamp_character_appearance(PlayerRecord &player) noexcept
    {
        player.hairLengthAt6DC = std::min<std::uint8_t>(player.hairLengthAt6DC, 5);
        player.hairColorAt6DD = std::min<std::uint8_t>(player.hairColorAt6DD, 9);
        player.eyeColorAt6DF = std::min<std::uint8_t>(player.eyeColorAt6DF, 16);
    }

    void edit_character_stats(bool creating, CharacterStatEditorRuntime &runtime)
    {
        const int user = runtime.currentUser();
        auto *player = runtime.playerForEdit(user);
        if (!player)
        {
            return;
        }
        const auto *race = runtime.raceData(player->raceId);
        if (!race)
        {
            return;
        }
        const auto *playerClass = runtime.classData(player->classId);
        if (!playerClass || !runtime.hostUserAndTemporaryBufferReady())
        {
            return;
        }

        send_host_control_0x91(user, runtime);
        runtime.pushRaceMessageBank();
        runtime.pushClassMessageBank();
        const bool expanded = runtime.expandedTerminalSupported();
        runtime.openStatForm(expanded ? 6 : 7, expanded);
        runtime.restoreMessageBank();
        if (!runtime.temporaryBufferReady())
        {
            leaveFailedEditor(user, runtime);
            return;
        }

        runtime.saveInitialCharacterPoints(user, static_cast<std::int16_t>(player->characterPointsAt6E2));
        clamp_character_appearance(*player);
        player->characterName.first[10] = '\0';
        player->characterName.last[18] = '\0';

        CharacterStatForm form{{},
                               {{{"Strength ", static_cast<std::int16_t>(race->minimumStrength), race->maximumStrength,
                                  player->effectiveStrength},
                                 {"Intellect", static_cast<std::int16_t>(race->minimumIntellect),
                                  race->maximumIntellect, player->effectiveIntellect},
                                 {"Willpower", static_cast<std::int16_t>(race->minimumWillpower),
                                  race->maximumWillpower, player->effectiveWillpower},
                                 {"Agility  ", static_cast<std::int16_t>(race->minimumAgility), race->maximumAgility,
                                  player->effectiveAgility},
                                 {"Health   ", static_cast<std::int16_t>(race->minimumHealth), race->maximumHealth,
                                  player->effectiveHealth},
                                 {"Charm    ", static_cast<std::int16_t>(race->minimumCharm), race->maximumCharm,
                                  player->effectiveCharm}}},
                               static_cast<std::int16_t>(player->characterPointsAt6E2),
                               expanded};

        addField(form.fields, "LOCALNAME", player->characterName.first);
        addField(form.fields, "LASTNAME", player->characterName.last);
        addField(form.fields, "RACE", race->name);
        addField(form.fields, "CLASS", playerClass->name);
        addStatFields(form.fields, "STR", form.stats[0]);
        addStatFields(form.fields, "INT", form.stats[1]);
        addStatFields(form.fields, "WISDOM", form.stats[2]);
        addStatFields(form.fields, "AGIL", form.stats[3]);
        addStatFields(form.fields, "HEALTH", form.stats[4]);
        addStatFields(form.fields, "CHAR", form.stats[5]);
        addField(form.fields, "HAIR_LEN", runtime.hairLengthName(player->hairLengthAt6DC));
        addField(form.fields, "HAIR_COL", runtime.hairColorName(player->hairColorAt6DD));
        addField(form.fields, "EYE_COL", runtime.eyeColorName(player->eyeColorAt6DF));
        addField(form.fields, "SAVE", "SAVE");

        if (!runtime.formDataAndTemporaryBufferReady())
        {
            leaveFailedEditor(user, runtime);
            return;
        }
        runtime.applyFormFields(form.fields);
        if (expanded)
        {
            runtime.refreshFormBackground();
        }
        else
        {
            appendLegacyInstructions(form, runtime);
        }
        if (!runtime.formControlReady())
        {
            leaveFailedEditor(user, runtime);
            return;
        }

        constexpr std::array<std::size_t, 14> fixedFields = {0x54,  0x78,  0x9c,  0xc0,  0x108, 0x12c, 0x174,
                                                             0x198, 0x1e0, 0x204, 0x24c, 0x270, 0x2b8, 0x2dc};
        for (const auto offset : fixedFields)
        {
            runtime.markFormFieldReadOnly(offset);
        }
        if (!creating)
        {
            runtime.markFormFieldReadOnly(0x0c);
        }

        runtime.startStatFormCallbacks();
        runtime.tell_user(user);
        if (expanded)
        {
            // 00404dad: the total CP minus the CP left, as a signed int, is the points already used.
            const auto used = static_cast<std::int32_t>(static_cast<std::int16_t>(player->characterPointsAt6FA)) -
                              static_cast<std::int32_t>(static_cast<std::int16_t>(player->characterPointsAt6E2));
            runtime.showCharacterPointStatus(*player, static_cast<std::uint32_t>(used));
        }
        runtime.restoreMessageBank();
        runtime.stopPolling(user);
    }

    void CharacterStatValidationRuntime::showRemainingCharacterPoints(const PlayerRecord &player,
                                                                      std::uint32_t pointsUsed)
    {
        display_remaining_character_points(player, pointsUsed, displayCapabilities(), *this);
    }

    std::int32_t validate_character_stat_field(int field, char *text, CharacterStatValidationRuntime &runtime)
    {
        auto *player = runtime.get_player(runtime.currentUser());
        if (!player || !text)
        {
            return runtime.validateAdditionalField(field, text);
        }

        const auto *race = runtime.get_race_data(player->raceId);
        if (!race)
        {
            return runtime.validateAdditionalField(field, text);
        }

        constexpr std::array<const char *, 6> formNames = {"TOT_STR",  "TOT_INT",    "TOT_WISDOM",
                                                           "TOT_AGIL", "TOT_HEALTH", "TOT_CHAR"};
        const std::array<std::uint32_t, 6> raceMinimums = {
            signedWordBits(race->minimumStrength),  signedWordBits(race->minimumIntellect),
            signedWordBits(race->minimumWillpower), signedWordBits(race->minimumAgility),
            signedWordBits(race->minimumHealth),    signedWordBits(race->minimumCharm)};
        std::array<std::uint32_t, 6> values{};
        std::uint32_t pointsUsed = 0;
        for (std::size_t index = 0; index < values.size(); ++index)
        {
            // TODO: fix (native behavior) - fsdxan's result is passed directly to
            // atol. A missing named field can therefore produce a null read.
            values[index] = parseFormNumber(runtime.formFieldValue(formNames[index]));
            pointsUsed += stat_amount_used(raceMinimums[index], values[index]);
        }

        if (field == 0)
        {
            if (text[0] == '\0')
            {
                runtime.setFormError("You have entered an invalid name!");
                return fieldRejected;
            }
            if (std::strlen(text) > 10)
            {
                runtime.setFormError("Your given name can only be 10 characters long!");
                return fieldRejected;
            }
            runtime.removeWhitespace(text);
            std::array<char, 11> copy{};
            std::strcpy(copy.data(), text);
            copy[10] = '\0';
            uppercaseFirstByte(text);
            if (!alphaOnlyUppercaseCopy(copy.data(), runtime))
            {
                return fieldRejected;
            }
            if (text[0] == '\0')
            {
                runtime.setFormError("You have entered an invalid name!");
                return fieldRejected;
            }
            return runtime.validateAdditionalField(field, text);
        }

        if (field == 1)
        {
            if (text[0] == '\0')
            {
                if (!runtime.blankLastNameAllowed())
                {
                    runtime.setFormError("You must enter a last name!");
                    return fieldRejected;
                }
                runtime.showRemainingCharacterPoints(*player, pointsUsed);
                return runtime.validateAdditionalField(field, text);
            }

            runtime.removeWhitespace(text);
            if (std::strlen(text) > 18)
            {
                runtime.setFormError("Your family name can only be 18 characters long!");
                return fieldRejected;
            }
            std::array<char, 19> copy{};
            std::strcpy(copy.data(), text);
            copy[18] = '\0';
            uppercaseFirstByte(text);
            if (!alphaOnlyUppercaseCopy(copy.data(), runtime))
            {
                return fieldRejected;
            }
            if (text[0] == '\0')
            {
                if (!runtime.blankLastNameAllowed())
                {
                    runtime.setFormError("You must enter a last name!");
                    return fieldRejected;
                }
                runtime.showRemainingCharacterPoints(*player, pointsUsed);
                return runtime.validateAdditionalField(field, text);
            }
            runtime.showRemainingCharacterPoints(*player, pointsUsed);
            return runtime.validateAdditionalField(field, text);
        }

        const auto *validation = validationForField(field);
        if (!validation)
        {
            return runtime.validateAdditionalField(field, text);
        }

        const auto index = validation->valueIndex;
        pointsUsed -= stat_amount_used(raceMinimums[index], values[index]);
        values[index] = parseFormNumber(text);
        pointsUsed += stat_amount_used(raceMinimums[index], values[index]);

        const auto proposed = values[index];
        const auto minimum = player->*(validation->minimum);
        if (proposed < static_cast<std::uint32_t>(minimum))
        {
            return rejectStatRange(runtime, validation->label, "lower", minimum);
        }

        const auto maximum = race->*(validation->maximum);
        const auto maximumBits = static_cast<std::uint32_t>(static_cast<std::int32_t>(maximum));
        if (proposed > maximumBits)
        {
            return rejectStatRange(runtime, validation->label, "higher", maximum);
        }

        if (pointsUsed > signedWordBits(player->characterPointsAt6FA))
        {
            runtime.setFormError(std::string("You may not assign that much to ") + validation->label);
            return fieldRejected;
        }

        runtime.showRemainingCharacterPoints(*player, pointsUsed);
        return runtime.validateAdditionalField(field, text);
    }

    void finish_character_stat_editor(std::int16_t result, NameValidationState &validationState,
                                      CharacterStatDoneRuntime &runtime)
    {
        const int user = runtime.currentUser();
        auto *player = runtime.get_player(user);
        send_host_control_0x90(user, runtime);
        if (!player)
        {
            return;
        }

        const auto *race = runtime.get_race_data(player->raceId);
        if (!race)
        {
            return;
        }

        int activeUsers = 0;
        for (int terminal = 0; terminal < runtime.terminalCount(); ++terminal)
        {
            if (runtime.isActiveGameUser(terminal))
            {
                ++activeUsers;
            }
        }

        runtime.selectGameMessageBank();
        runtime.switchHostTerminal(user, 0);
        runtime.setHostModuleToGame(user);
        runtime.setHostSubstate(user, 0x82);
        const bool editingExisting = runtime.editingExistingCharacter();

        if (result != 0)
        {
            const std::array<std::uint32_t, 6> values = {formNumber(6, runtime),  formNumber(9, runtime),
                                                         formNumber(12, runtime), formNumber(15, runtime),
                                                         formNumber(18, runtime), formNumber(21, runtime)};
            const std::array<std::uint32_t, 6> raceMinimums = {
                signedWordBits(race->minimumStrength),  signedWordBits(race->minimumIntellect),
                signedWordBits(race->minimumWillpower), signedWordBits(race->minimumAgility),
                signedWordBits(race->minimumHealth),    signedWordBits(race->minimumCharm)};
            std::uint32_t pointsUsed = 0;
            for (std::size_t index = 0; index < values.size(); ++index)
            {
                pointsUsed += stat_amount_used(raceMinimums[index], values[index]);
            }

            player->characterPointsAt6E2 =
                static_cast<std::uint16_t>(player->characterPointsAt6FA - static_cast<std::uint16_t>(pointsUsed));
            player->effectiveStrength = player->strength = static_cast<std::uint16_t>(values[0]);
            player->effectiveIntellect = player->intellect = static_cast<std::uint16_t>(values[1]);
            player->effectiveWillpower = player->willpower = static_cast<std::uint16_t>(values[2]);
            player->effectiveAgility = player->agility = static_cast<std::uint16_t>(values[3]);
            player->effectiveHealth = player->health = static_cast<std::uint16_t>(values[4]);
            player->effectiveCharm = player->charm = static_cast<std::uint16_t>(values[5]);

            // TODO: fix (native behavior) - these form copies are unbounded and
            // only receive forced terminators after whitespace removal and scans.
            std::strcpy(player->characterName.last, runtime.formFieldText(1));
            runtime.removeWhitespace(player->characterName.last);
            const bool validLastName = alphaOnly(player->characterName.last);
            player->characterName.last[18] = '\0';
            if (player->characterName.last[0] == '\0' && !runtime.blankLastNameAllowed() && !editingExisting)
            {
                abandonCharacterCreation(user,
                                         "You MUST have a last name!\r"
                                         "You will have to start over again.\rPress Enter.",
                                         runtime);
                return;
            }
            if (!validLastName)
            {
                abandonCharacterCreation(user,
                                         "Your last name contains invalid characters!\r"
                                         "You will have to start over again.\rPress Enter.",
                                         runtime);
                return;
            }

            player->hairColorAt6DD = runtime.formFieldOrdinal(23);
            player->hairLengthAt6DC = runtime.formFieldOrdinal(22);
            player->eyeColorAt6DF = runtime.formFieldOrdinal(24);

            if (!editingExisting)
            {
                const char *submitted = runtime.skipWhitespace(runtime.formFieldText(0));
                std::strcpy(player->characterName.first, submitted);
                runtime.removeWhitespace(player->characterName.first);
                const bool validFirstName = alphaOnly(player->characterName.first);
                player->characterName.first[10] = '\0';
                if (player->characterName.first[0] == '\0' || !validFirstName)
                {
                    runtime.append(brightRed);
                    abandonCharacterCreation(user,
                                             "The name you have chosen is invalid!\r"
                                             "You will have to start over again.\rPress Enter.",
                                             runtime);
                    return;
                }

                uppercaseFirstByte(player->characterName.first);
                std::array<char, 11> uppercaseName{};
                std::strcpy(uppercaseName.data(), player->characterName.first);
                uppercaseName[10] = '\0';
                for (char &value : uppercaseName)
                {
                    if (value == '\0')
                    {
                        break;
                    }
                    value = static_cast<char>(std::toupper(static_cast<unsigned char>(value)));
                }
                std::int32_t parsedCommand = 0;
                if (runtime.parseCommand(parsedCommand, uppercaseName.data()) != 0)
                {
                    runtime.append(brightRed);
                    abandonCharacterCreation(user,
                                             "The name you have chosen is already in use!\r"
                                             "You will have to start over again.\rPress Enter.",
                                             runtime);
                    return;
                }
                player->flagsAt700 &= 0xdfffu;
                runtime.setHostModuleToGame(user);
                runtime.setHostSubstate(user, 0x14);
                runtime.clrprf();
            }
            else
            {
                uppercaseFirstByte(player->characterName.first);
                runtime.showStatus(user);
                runtime.clrprf();
            }

            if (runtime.hasPersistentCharacterKey())
            {
                player->flagsAt700 |= 0x8000u;
            }
            else
            {
                player->flagsAt700 &= 0x7fffu;
                if (editingExisting)
                {
                    runtime.setHostModuleToGame(user);
                    runtime.setHostSubstate(user, 0x38);
                    runtime.append("You have previously created a character while you where paying.\r");
                    runtime.append("As unpaid accounts may not save characters, you may not play this\r");
                    runtime.append("character until you have switched to a paying class again.\r");
                    runtime.tell_user(user);
                }
            }

            runtime.calculateSecondaryStats(user, player->legacyExperience > 0 ? 2 : 0);
            runtime.savePlayer(user);
            if (player->suicidePasswordAt6E4[0] == '\0')
            {
                showSuicidePasswordNotice(user, runtime);
            }

            if (activeUsers >= runtime.maximumConcurrentGameUsers())
            {
                reportGameFull(user, validationState, runtime);
            }
            else if (!runtime.hostUserIsHidden(user) && (player->flagsAt700 & 0x2000u) != 0)
            {
                player->flagsAt7C8 &= 0xffbfu;
                announceRealmEntry(user, *player, runtime);
                runtime.enterFullscreenHostMode(user);
            }
        }
        else
        {
            if (!editingExisting || (player->flagsAt7C8 & 0x0040u) != 0)
            {
                returnToMainMenu(user, runtime);
            }
            else if (activeUsers >= runtime.maximumConcurrentGameUsers())
            {
                reportGameFull(user, validationState, runtime);
            }
            else if (!runtime.hostUserIsHidden(user) && (player->flagsAt700 & 0x2000u) != 0)
            {
                announceRealmEntry(user, *player, runtime);
                runtime.setHostModuleToGame(user);
                runtime.setHostSubstate(user, 0x82);
            }
        }

        // TODO: fix (native behavior) - the successful save path persists the
        // player before this date word is changed. Existing characters may leave
        // the new value only in memory until a later save.
        player->publicValueAt7C6 = static_cast<std::int16_t>(runtime.today());
        if ((player->flagsAt700 & 0x2000u) != 0 && runtime.hostSubstate(user) != 0x38)
        {
            runtime.appendPrompt(user);
        }
        runtime.restoreHostInputFunction(user);
        runtime.resetMessageBank();

        if ((player->flagsAt700 & 0x2000u) == 0)
        {
            if (result == 0)
            {
                // This intentionally repeats the earlier menu path for a cancelled
                // new-character form, matching the DLL's common tail.
                returnToMainMenu(user, runtime);
            }
            else
            {
                runtime.append(brightCyan);
                runtime.append("Please wait - Validating your name.\r ");
                runtime.tell_user(user);
                runtime.clrprf();
                player->validationScanPositionAt7CC = 0;
                player->flagsAt7C8 |= 1u;
                runtime.beginNameValidationPolling(user);
            }
        }
        else if (runtime.hostSubstate(user) != 0x38)
        {
            runtime.beginGameUserPolling(user);
        }
        runtime.rebuildActiveUserList();
    }

} // namespace wccmmud
