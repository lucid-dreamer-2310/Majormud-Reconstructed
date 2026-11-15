#include "session_entry_methods.hpp"
#include "session_entry_text.hpp"

#include <cstdio>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {
        namespace text = session_entry_text;

        template <class... Args> std::string formatText(const char *format, Args... args)
        {
            const auto length = std::snprintf(nullptr, 0, format, args...);
            std::string result(static_cast<std::size_t>(length) + 1, '\0');
            std::snprintf(result.data(), result.size(), format, args...);
            result.resize(static_cast<std::size_t>(length));
            return result;
        }

        std::int16_t lowSignedWord(std::int32_t value)
        {
            const auto bits = static_cast<std::uint16_t>(value);
            std::int16_t result;
            std::memcpy(&result, &bits, sizeof(result));
            return result;
        }

        class SessionDispatcher
        {
                SessionEntryState &state;
                SessionEntryRuntime &runtime;

                int user() const
                {
                    return runtime.currentUser();
                }

                SessionEntryHostUser &host()
                {
                    return runtime.currentHostUser();
                }

                SessionEntryScratch &scratch()
                {
                    return runtime.scratch(user());
                }

                SessionEntryAccess &access()
                {
                    return runtime.access(user());
                }

                int count() const
                {
                    return runtime.argumentCount();
                }

                char *word()
                {
                    return runtime.argument(0);
                }

                int choice()
                {
                    return runtime.upperByte(static_cast<std::uint8_t>(*word()));
                }

                void say(std::string_view value)
                {
                    runtime.append(value);
                }

                void tell()
                {
                    runtime.tell_user(user());
                }

                void substate(std::int32_t value)
                {
                    host().substateAt1C = value;
                }

                std::uint32_t finish(bool resetBank = false)
                {
                    if (resetBank)
                    {
                        runtime.resetMessageBank();
                    }
                    runtime.diagnosticDisplay(11);
                    return 1;
                }

                void menuAndPrompt()
                {
                    runtime.mainMenu(user());
                    say(text::normalColour);
                    tell();
                }

                void returnToMenu()
                {
                    menuAndPrompt();
                    substate(0x38);
                }

                void gamePrompt()
                {
                    say(text::gamePromptNewline);
                    say(text::normalColour);
                    tell();
                }

                void sysopPrompt()
                {
                    say(text::sysopPromptNewline);
                    say(text::normalColour);
                    tell();
                }

                void startListing(const char *filename)
                {
                    runtime.btuxnf(user(), 0, -19, 0x16, text::listingContinue);
                    runtime.listFileWithReleaseNoteCallback(filename);
                }

                template <std::size_t Size> void page(const std::string_view (&lines)[Size])
                {
                    for (const auto line : lines)
                    {
                        say(line);
                    }
                }

                std::uint32_t initializeMenu()
                {
                    runtime.clearAutocombatInfo(user());
                    host().flagsAt00 |= 0x2000u;
                    runtime.btuxnf(user(), 0, 0x13);
                    runtime.btutsw(user(), 0);
                    runtime.btumil(user(), 0xfe);
                    if (!runtime.hasKey(state.freePlayKey))
                    {
                        host().creditRateAt4C = static_cast<std::uint16_t>(state.creditConsumption);
                    }
                    else
                    {
                        host().creditRateAt4C = 0;
                    }
                    access().diagnosticAt00 = 0;
                    if (!runtime.hasKey(state.sysopKey) || runtime.inactiveKeyGate())
                    {
                        access().sysopAt01 = 0;
                    }
                    else
                    {
                        access().sysopAt01 = 1;
                    }
                    if (!runtime.hasKey(state.assistantKey) || runtime.inactiveKeyGate())
                    {
                        access().assistantAt02 = 0;
                    }
                    else
                    {
                        access().assistantAt02 = 1;
                    }
                    if (!runtime.hasKey(state.keyAt482DC0))
                    {
                        access().keyAt03 = 0;
                    }
                    else if (access().assistantAt02 == 0 && access().sysopAt01 == 0)
                    {
                        access().keyAt03 = 1;
                    }
                    else
                    {
                        access().keyAt03 = 0;
                    }
                    if (!runtime.hasKey(state.keyAt482DBC))
                    {
                        access().keyAt04 = 0;
                    }
                    else if (access().assistantAt02 == 0 && access().sysopAt01 == 0)
                    {
                        access().keyAt04 = 1;
                    }
                    else
                    {
                        access().keyAt04 = 0;
                    }
                    runtime.savePlayer(user());
                    runtime.clearPlayer(user());
                    say(text::normalColour);
                    runtime.selectMessageBank(state.gameMessageBank);
                    scratch().byteAt95 = 0;
                    if (!scratch().inputBufferAt50)
                    {
                        scratch().inputBufferAt50 = runtime.acquireTextBuffer();
                    }
                    scratch().inputPositionAt54 = 0;
                    scratch().flagsAt00 &= ~0x10u;
                    if (!state.pendingCharacterInfo)
                    {
                        if (scratch().characterInfoAtA4)
                        {
                            runtime.releaseTextBuffer(scratch().characterInfoAtA4);
                            scratch().characterInfoAtA4 = nullptr;
                        }
                    }
                    else
                    {
                        if (!scratch().characterInfoAtA4)
                        {
                            scratch().characterInfoAtA4 = runtime.acquireTextBuffer();
                        }
                        // TODO: native behavior: the host response is copied without a
                        // length check into the pooled 256-byte buffer (004056bb..004056dc).
                        std::strcpy(scratch().characterInfoAtA4, state.pendingCharacterInfo);
                    }
                    runtime.mainMenu(user());
                    runtime.resetMessageBank();
                    say(text::normalColour);
                    tell();
                    substate(0x38);
                    runtime.resetMessageBank();
                    runtime.diagnosticDisplay(11);
                    state.pendingCharacterInfo = nullptr;
                    return 1;
                }

                std::uint32_t sysopMenuInput()
                {
                    if (count() == 0)
                    {
                        if ((host().flagsAt00 & 2u) == 0)
                        {
                            say(text::sysopMenu);
                            say(text::sysopPrompt);
                        }
                        else
                        {
                            say(text::sysopPromptNewline);
                        }
                        say(text::normalColour);
                        tell();
                    }
                    else if (choice() == 'X')
                    {
                        substate(0x38);
                        menuAndPrompt();
                    }
                    else if (choice() == 'R')
                    {
                        state.offlineRecoveryRequired = 1;
                        say(text::obsoleteReindex);
                        tell();
                    }
                    else if (choice() == 'E')
                    {
                        runtime.editIniFile();
                    }
                    else if (choice() == 'B')
                    {
                        runtime.editSysopBulletin();
                    }
                    else if (choice() == 'A')
                    {
                        runtime.listAddonCodes();
                    }
                    else if (choice() == 'D')
                    {
                        runtime.beginUserXref();
                    }
                    else if (choice() == 'H')
                    {
                        runtime.beginUserItemXref();
                    }
                    else if (choice() == 'L')
                    {
                        say(formatText(text::currentMinutesLimit, state.defunctMinutes));
                        say(formatText(text::currentDaysLimit, state.defunctDays));
                        say(formatText(text::currentExperienceLimit, state.defunctExperience));
                        say(text::defunctUsersListed);
                        say(text::newMinutesLimit);
                        tell();
                        substate(0x16);
                        return finish(); // the original leaves the selected bank here
                    }
                    else if (choice() == 'I')
                    {
                        startListing(text::sysopInstructionsFile);
                        return finish(true);
                    }
                    else if (choice() == 'N')
                    {
                        startListing(text::sysopReleaseFile);
                        return finish(true);
                    }
                    else if (choice() == 'S')
                    {
                        startListing(text::sysopHelpFile);
                        return finish(true);
                    }
                    else if (choice() == 'U')
                    {
                        substate(0x0c);
                        say(text::brightRed);
                        say(text::updateWarning1);
                        say(text::updateWarning2);
                        say(text::updateWarning3);
                        say(text::newline); // original "Error\r" + 5
                        say(text::updateFileQuestion);
                        say(text::normalColour);
                        tell();
                    }
                    else if (choice() == 'C')
                    {
                        const bool permanent = runtime.upperByte(static_cast<std::uint8_t>(word()[1])) == 'P';
                        const bool started =
                            permanent ? runtime.beginClearingPermanentInfo() : runtime.beginClearingEvilPoints();
                        if (!started)
                        {
                            say(text::clearingFailed);
                        }
                        else
                        {
                            say(text::clearing);
                            substate(0x0e);
                        }
                        tell();
                    }
                    else
                    {
                        sysopPrompt();
                    }
                    return finish(true);
                }

                std::uint32_t updateFileInput()
                {
                    if (count() == 0)
                    {
                        say(text::updateFilenamePrompt);
                        say(text::normalColour);
                        tell();
                    }
                    else
                    {
                        runtime.restoreInput();
                        // No special X exit gate: the original passes it to begin_updating.
                        if (!runtime.beginUpdating(runtime.input()))
                        {
                            say(text::invalidUpdateFile);
                            sysopPrompt();
                            substate(0x0b);
                        }
                        else
                        {
                            substate(0x0d);
                            say(text::updateInProgress);
                            say(text::doNotHangUp);
                            say(text::updating);
                            tell();
                        }
                    }
                    return finish();
                }

                std::uint32_t cancelMaintenance(bool reindex)
                {
                    if (count() == 1 && choice() == 'X')
                    {
                        runtime.stopPolling(user());
                        say(reindex ? text::cancelledRecoveryNeeded : text::cancelled);
                        sysopPrompt();
                        substate(0x0b);
                    }
                    else
                    {
                        say(reindex ? text::reindexing : text::clearing);
                        tell();
                    }
                    return finish();
                }

                std::uint32_t confirmUserDeletion(bool itemUser)
                {
                    if (!itemUser && (host().flagsAt00 & 2u) != 0)
                    {
                        say(text::deleteUserPrompt);
                        tell();
                        return finish();
                    }
                    const bool yes = count() != 0 && choice() == 'Y';
                    if (itemUser)
                    {
                        state.deleteItemUser = static_cast<std::uint8_t>(yes);
                    }
                    else
                    {
                        state.deleteDefunctUser = static_cast<std::uint8_t>(yes);
                    }
                    if (count() == 1 && choice() == 'X')
                    {
                        if (itemUser)
                        {
                            runtime.clearUserItemXrefStatus();
                        }
                        say(text::cancelledCheckingUsers);
                        runtime.stopPolling(user());
                        sysopPrompt();
                        substate(0x0b);
                    }
                    else
                    {
                        say(text::emptyText); // the terminating NUL of the name prompt
                        tell();
                        substate(itemUser ? 0x13 : 0x10);
                    }
                    return finish();
                }

                std::uint32_t renameInput()
                {
                    if (count() == 0)
                    {
                        say(text::newNamePrompt);
                        tell();
                    }
                    else if (runtime.sameas(word(), text::exitKeyword) != 0)
                    {
                        gamePrompt();
                        runtime.clearPlayer(user());
                        substate(0x38);
                    }
                    else if (std::strlen(word()) >= 11)
                    {
                        say(text::nameTooLong);
                        say(text::tryAnotherName);
                        tell();
                    }
                    else
                    {
                        std::int32_t command;
                        if (runtime.parseCommand(command, word()))
                        {
                            say(text::nameIsCommand);
                            say(text::tryAnotherName);
                            tell();
                        }
                        else
                        {
                            bool valid = true;
                            runtime.removeWhitespace(word());
                            for (std::uint32_t i = 0; i < std::strlen(word()); ++i)
                            {
                                if ((runtime.characterType(static_cast<std::uint8_t>(word()[i])) & 0x0c) == 0)
                                {
                                    valid = false;
                                }
                            }
                            if (std::strlen(word()) == 0 || !valid)
                            {
                                say(text::brightRed);
                                say(text::invalidName);
                                say(text::tryAnotherName);
                                tell();
                                return finish();
                            }
                            auto *player = runtime.getPlayer(user());
                            if (!player)
                            {
                                say(text::error);
                                tell();
                                runtime.clearPlayer(user());
                                substate(0x38);
                            }
                            else
                            {
                                std::strcpy(player->name, word());
                                player->name[0] =
                                    static_cast<char>(runtime.upperByte(static_cast<std::uint8_t>(player->name[0])));
                                say(text::validatingName);
                                tell();
                                runtime.clrprf();
                                player->validationScanPositionAt7CC = 0;
                                player->flagsAt7C8 |= 1;
                                substate(0x14);
                                runtime.beginPolling(user(), SessionEntryPolling::validateName);
                            }
                        }
                    }
                    return finish();
                }

                std::uint32_t editDefunctLimit(int stage)
                {
                    auto &limit = stage == 0x16   ? state.defunctMinutes
                                  : stage == 0x17 ? state.defunctDays
                                                  : state.defunctExperience;
                    if (count() != 0 && runtime.decimalLong(word()) > 0)
                    {
                        limit = runtime.decimalLong(word()); // preserve the second conversion
                    }
                    if (stage == 0x16)
                    {
                        say(formatText(text::minutesLimit, state.defunctMinutes));
                        say(text::newDaysLimit);
                    }
                    else if (stage == 0x17)
                    {
                        say(formatText(text::daysLimit, state.defunctDays));
                        say(text::newExperienceLimit);
                    }
                    else
                    {
                        say(formatText(text::experienceLimit, state.defunctExperience));
                        say(text::sysopPrompt);
                    }
                    tell();
                    substate(stage == 0x18 ? 0x0b : stage + 1);
                    return finish();
                }

                std::uint32_t addonNumberInput()
                {
                    if (count() == 0)
                    {
                        say(text::addonNumberPrompt);
                    }
                    else if (choice() == 'X')
                    {
                        say(text::sysopMenu);
                        say(text::sysopPrompt);
                        substate(0x0b);
                    }
                    else if (runtime.decimalLong(word()) == 0)
                    {
                        say(text::addonMustBeNumber);
                        say(text::addonNumberPrompt);
                    }
                    else
                    {
                        scratch().addonNumberAt14 = runtime.decimalLong(word());
                        say(text::addonCodePrompt);
                        substate(0x1a);
                    }
                    tell();
                    return finish();
                }

                std::uint32_t addonCodeInput()
                {
                    if (count() == 0)
                    {
                        say(text::addonCodePrompt);
                    }
                    else if (choice() == 'X' && word()[1] == '\0')
                    {
                        say(text::sysopMenu);
                        say(text::sysopPrompt);
                        substate(0x0b);
                    }
                    else
                    {
                        const auto file = runtime.openFile(text::addonFile, text::appendTextMode);
                        if (file == 0)
                        {
                            say(text::addonOpenError);
                        }
                        else
                        {
                            runtime.writeAddonFileLine(file, text::addonFileLine, scratch().addonNumberAt14, word());
                            runtime.closeFile(file);
                            say(text::activationAdded);
                            runtime.clearAddonCommandMap();
                        }
                        say(text::sysopPrompt);
                        substate(0x0b);
                    }
                    tell();
                    return finish();
                }

                std::uint32_t offerRaceChoice(std::int32_t next)
                {
                    say(text::brightWhite);
                    say(text::chooseRace);
                    tell();
                    runtime.displayRaceList(false);
                    runtime.selectMessageBank(state.gameMessageBank);
                    runtime.appendMessage(4);
                    runtime.resetMessageBank();
                    tell();
                    substate(next);
                    return finish(true);
                }

                std::uint32_t chooseRace()
                {
                    if (count() == 0)
                    {
                        say(text::mustChooseRace);
                        tell();
                        return finish(true);
                    }
                    if (choice() == 'X')
                    {
                        returnToMenu();
                        return finish(true);
                    }
                    if (choice() == '?' || runtime.sameas(word(), text::raceClassHelpKeyword) != 0)
                    {
                        if (count() == 1)
                        {
                            runtime.displayRaceList(false);
                        }
                        else
                        {
                            runtime.restoreInput();
                            runtime.helpText(runtime.argument(1));
                        }
                        return finish(true);
                    }
                    const auto race = runtime.decimalLong(word());
                    if (host().substateAt1C == 0x49)
                    {
                        if (!runtime.oneTimeRaceChange(runtime.currentAccount(), lowSignedWord(race)))
                        {
                            say(text::invalidRace);
                            tell();
                            return finish(true);
                        }
                        say(text::brightWhite);
                        if (state.changeClassAfterRace == 0)
                        {
                            say(text::raceChangeComplete);
                            say(text::raceChangeTimeLimit);
                            say(text::pressEnter);
                            substate(0x38);
                        }
                        else
                        {
                            say(text::chooseClass);
                            runtime.displayClassList(false);
                            runtime.selectMessageBank(state.gameMessageBank);
                            runtime.appendMessage(5);
                            runtime.resetMessageBank();
                            substate(0x4a);
                        }
                        tell();
                    }
                    else
                    {
                        if (!runtime.setPlayerRaceIfValid(user(), static_cast<std::uint16_t>(race)))
                        {
                            say(text::invalidRace);
                            tell();
                            return finish(true);
                        }
                        say(text::brightWhite);
                        say(text::chooseClass);
                        runtime.displayClassList(false);
                        runtime.selectMessageBank(state.gameMessageBank);
                        runtime.appendMessage(5);
                        runtime.resetMessageBank();
                        tell();
                        substate(0x34);
                    }
                    return finish(true);
                }

                std::uint32_t chooseClass()
                {
                    if (count() == 0)
                    {
                        say(text::brightWhite);
                        say(text::mustChooseClass);
                        tell();
                        return finish(true);
                    }
                    if (choice() == 'X')
                    {
                        returnToMenu();
                        return finish(true);
                    }
                    if (choice() == '?' || runtime.sameas(word(), text::raceClassHelpKeyword) != 0)
                    {
                        if (count() == 1)
                        {
                            runtime.displayClassList(false);
                            runtime.resetMessageBank();
                        }
                        else
                        {
                            runtime.restoreInput();
                            runtime.helpText(runtime.argument(1));
                        }
                        return finish(); // class help differs from the race-help tail
                    }
                    const auto profession = runtime.decimalLong(word());
                    if (host().substateAt1C == 0x4a)
                    {
                        if (!runtime.oneTimeClassChange(runtime.currentAccount(), lowSignedWord(profession)))
                        {
                            say(text::invalidClass);
                            tell();
                            return finish(true);
                        }
                        say(text::brightWhite);
                        say(text::classChangeComplete);
                        say(text::raceChangeTimeLimit);
                        say(text::pressEnter);
                        tell();
                        substate(0x38);
                    }
                    else
                    {
                        if (!runtime.setPlayerClassIfValid(user(), static_cast<std::uint16_t>(profession)))
                        {
                            say(text::brightWhite);
                            say(text::invalidClass);
                            tell();
                            return finish(true);
                        }
                        const auto *player = runtime.getPlayer(user());
                        if ((!player || player->legalScore < 1) && state.askEvilAlignment != 0)
                        {
                            runtime.selectMessageBank(state.gameMessageBank);
                            runtime.appendMessage(1);
                            runtime.appendMessage(2);
                            runtime.resetMessageBank();
                            tell();
                            substate(0x3a);
                        }
                        else
                        {
                            runtime.rollStats(user());
                            runtime.editCharacterStats(true);
                        }
                    }
                    return finish(true);
                }

                std::uint32_t enterGame()
                {
                    std::int32_t active = 0;
                    if (state.checkDatabaseVersion != 0 && runtime.databaseVersionMismatch() != 0)
                    {
                        for (int i = 0; state.automaticUpdateOpen != 0 && i < 100; ++i)
                        {
                            runtime.automaticUpdatePolling();
                        }
                        if (runtime.databaseVersionMismatch() != 0)
                        {
                            say(text::databaseProblem);
                            if (state.automaticUpdateOpen == 0)
                            {
                                say(text::databaseNotAutomatic);
                                say(text::reapplyUpdate);
                            }
                            else
                            {
                                say(text::retryDatabase);
                            }
                            tell();
                            return finish(true);
                        }
                    }
                    for (int i = 0; i < runtime.terminalCount(); ++i)
                    {
                        if (runtime.isActiveGameUser(i))
                        {
                            ++active;
                        }
                    }
                    if (active >= state.maximumUsers)
                    {
                        say(text::brightWhite);
                        say(text::gameFull);
                        say(text::upgradeLicense);
                        say(text::gamePrompt);
                        say(text::normalColour);
                        tell();
                        if (state.userLimitReported == 0)
                        {
                            state.userLimitReported = 1;
                            runtime.internalError(text::tooManyUsers, -1);
                        }
                        return finish(true);
                    }
                    if (!runtime.hasKey(state.playKey) ||
                        (runtime.hasKey(state.restrictedKey) && !runtime.hasKey(state.sysopKey)))
                    {
                        say(text::brightWhite);
                        say(text::noPlayKey);
                        say(text::askForAccess);
                        say(text::gamePrompt);
                        say(text::normalColour);
                        tell();
                        return finish(true);
                    }
                    if (state.remoteHostEnabled != 0 && runtime.currentChannelIdentityByte() == 'd' &&
                        !runtime.remotePlayAllowed(user()))
                    {
                        say(text::brightWhite);
                        say(text::remotePlayDenied);
                        say(text::purchaseRequest);
                        say(text::purchaseContact);
                        say(text::gamePrompt);
                        say(text::normalColour);
                        tell();
                        return finish(true);
                    }
                    state.activeUserCount = active;
                    if (state.creditConsumption > 0 && !runtime.testCredits(user(), state.creditConsumption, 0) &&
                        !runtime.hasKey(state.freePlayKey) && !runtime.hasKey(state.creditExemptionKey))
                    {
                        say(text::resourceErrorColour);
                        say(text::outOfCredits);
                        gamePrompt();
                        return finish(true);
                    }
                    // Ghidra incorrectly associates this test with an earlier pointer.
                    // 00406cc8 calls load_player, then TEST EAX,EAX at the call return.
                    if (runtime.loadPlayer(user()) == 0)
                    {
                        runtime.btuxnf(user(), 0, 0x13);
                        runtime.createPlayer(user());
                        return offerRaceChoice(0x33);
                    }
                    auto *player = runtime.getPlayer(user());
                    if (!player)
                    {
                        runtime.diagnosticDisplay(11);
                        return 0; // no rstmbk on this native return
                    }
                    if ((player->flagsAt7C8 & 0x40) != 0)
                    {
                        runtime.editCharacterStats(false);
                        return finish(true);
                    }
                    if (!runtime.hasKey(state.characterSaveKey))
                    {
                        player->flagsAt700 &= 0x7fffu;
                        say(text::paidCharacterExists);
                        say(text::unpaidCannotSave);
                        say(text::switchToPayingClass);
                        tell();
                        substate(0x38);
                        return finish(true);
                    }
                    player->flagsAt700 |= 0x8000u;
                    if (state.unpaidLevelLimit < player->level && !runtime.hasKey(state.unpaidLevelExemptionKey))
                    {
                        say(text::unpaidLevelLimit);
                        say(text::purchaseTime);
                        say(text::playingMajorMud);
                        substate(0x38);
                        return finish(true); // native leaves the rejection text buffered
                    }
                    runtime.setupFullscreenHost(user());
                    runtime.appendMessage(0x4d);
                    tell();
                    runtime.displayRecoveryModeStatus();
                    runtime.beginPolling(user(), SessionEntryPolling::user);
                    if (access().runtimeStateAt0C == 3)
                    {
                        access().runtimeStateAt0C = 4;
                    }
                    substate(0x82);
                    runtime.displaySysopBulletin();
                    if (state.combatRoomPolicy == 2)
                    {
                        say(text::tournamentEnabled);
                        tell();
                        if (player->publicValueAt706 == 0)
                        {
                            player->mapNumber = 1;
                            player->roomNumber = 0xe0;
                        }
                    }
                    runtime.displayRoomDescription(user(), player->roomDescriptionModeAt5F0, false, -1);
                    runtime.prompt(user());
                    tell();
                    if ((runtime.hostUser(user()).flagsAt00 & 0x4000u) == 0)
                    {
                        say(text::erasePrompt);
                        say(formatText(text::enteredRealm, runtime.playerName(user())));
                        runtime.tellGame(user(), 1, 1, 0xff);
                    }
                    runtime.checkKillUser(nullptr, user());
                    runtime.resetMessageBank();
                    runtime.rebuildActiveUserOrder();
                    return finish();
                }

                std::uint32_t mainMenuInput()
                {
                    runtime.stopPolling(user());
                    if (runtime.sameas(word(), text::sysopKeyword) != 0 && access().sysopAt01 != 0)
                    {
                        substate(0x0b);
                        say(text::sysopMenu);
                        say(text::sysopPrompt);
                        say(text::normalColour);
                        tell();
                        return finish(true);
                    }
                    if (runtime.sameas(word(), text::changeRaceKeyword) != 0 &&
                        runtime.canChangeRace(runtime.currentAccount()))
                    {
                        substate(0x46);
                        say(text::readRaceHelp);
                        tell();
                        return finish(true);
                    }
                    if (count() >= 1 && (choice() == 'P' || choice() == 'E'))
                    {
                        return enterGame();
                    }
                    if (count() >= 1 && choice() == 'V' && state.vacationEnabled != 0)
                    {
                        runtime.vacationMenu();
                        tell();
                        substate(0x3b);
                        return finish(true);
                    }
                    if (count() >= 1 && choice() == 'X')
                    {
                        runtime.cleanupWhenUserLeaves(user());
                        runtime.clearPlayer(user());
                        host().flagsAt00 &= ~0x2000u;
                        runtime.appendMessage(0x4f);
                        runtime.restoreInputTransfer();
                        runtime.resetMessageBank();
                        if (scratch().inputBufferAt50)
                        {
                            runtime.releaseTextBuffer(scratch().inputBufferAt50);
                            scratch().inputBufferAt50 = nullptr;
                            scratch().inputPositionAt54 = 0;
                        }
                        runtime.restoreFullscreenHost(user());
                        runtime.diagnosticDisplay(11);
                        return 0;
                    }
                    if (count() >= 1 && choice() == 'R')
                    {
                        startListing(text::releaseNotesFile);
                        return finish(true);
                    }
                    if (count() >= 1 && choice() == 'H')
                    {
                        say(text::normalColour);
                        runtime.helpText(nullptr);
                        say(text::normalColour);
                        say(text::helpPrompt);
                        say(text::normalColour);
                        tell();
                        substate(0x39);
                        return finish(true);
                    }
                    if (count() >= 1 && choice() == 'I')
                    {
                        if ((runtime.accountFlagsAtD0() & 1) == 0)
                        {
                            page(text::acknowledgementsPlain);
                        }
                        else
                        {
                            page(text::acknowledgementsAnsi);
                        }
                        say(text::gamePrompt);
                        say(text::normalColour);
                        tell();
                        return finish(true);
                    }
                    if (count() >= 1 && choice() == 'C')
                    {
                        if ((runtime.accountFlagsAtD0() & 1) == 0)
                        {
                            page(text::statisticsPlain);
                        }
                        else
                        {
                            page(text::statisticsAnsi);
                        }
                        say(text::gamePrompt);
                        say(text::normalColour);
                        tell();
                        return finish(true);
                    }
                    if (count() >= 1 && choice() == 'A')
                    {
                        if ((runtime.accountFlagsAtD0() & 1) == 0)
                        {
                            page(text::creditsPlain);
                        }
                        else
                        {
                            page(text::creditsAnsi);
                        }
                        say(text::gamePrompt);
                        say(text::normalColour);
                        tell();
                        return finish(true);
                    }
                    if (count() >= 1 && choice() == 'T')
                    {
                        runtime.displayOnlyTopTen();
                        gamePrompt();
                        return finish(true);
                    }
                    if (count() >= 1 && choice() == 'G')
                    {
                        runtime.displayTopGangs(10);
                        gamePrompt();
                        return finish(true);
                    }
                    if (count() >= 1 && (choice() == 'S' || choice() == 'W'))
                    {
                        runtime.displayScanOfUsers(false);
                        gamePrompt();
                        return finish(true);
                    }
                    if (count() == 0 || !runtime.dispatchAddonCommand())
                    {
                        if ((host().flagsAt00 & 2u) == 0 && count() == 0)
                        {
                            menuAndPrompt();
                        }
                        else
                        {
                            if (count() != 0)
                            {
                                say(text::invalidOption);
                            }
                            gamePrompt();
                        }
                        runtime.resetMessageBank();
                    }
                    return finish();
                }

                std::uint32_t helpInput()
                {
                    if (count() >= 1 && choice() == 'X')
                    {
                        returnToMenu();
                    }
                    else if (count() == 0 || (count() == 1 && *word() == '?'))
                    {
                        const bool displayTopics = (host().flagsAt00 & 2u) == 0;
                        say(text::normalColour);
                        if (displayTopics)
                        {
                            runtime.helpText(nullptr);
                            say(text::normalColour);
                        }
                        say(text::helpPrompt);
                        say(text::normalColour);
                        tell();
                    }
                    else
                    {
                        say(text::normalColour);
                        if (count() < 2 || runtime.sameas(word(), text::helpKeyword) == 0)
                        {
                            runtime.restoreInput();
                            runtime.helpText(runtime.input());
                        }
                        else
                        {
                            runtime.restoreInput();
                            runtime.helpText(runtime.argument(1));
                        }
                        say(text::normalColour);
                        say(text::helpPrompt);
                        say(text::normalColour);
                        tell();
                    }
                    return finish(true);
                }

                std::uint32_t alignmentInput()
                {
                    auto *player = runtime.getPlayer(user());
                    if (count() == 1 && choice() == 'Y')
                    {
                        if (player)
                        {
                            player->robberyRestrictionAt544 = -10;
                            player->legalScore = -51;
                        }
                    }
                    else
                    {
                        if (count() != 1 || choice() != 'N')
                        {
                            say(text::answerYesOrNo);
                            runtime.selectMessageBank(state.gameMessageBank);
                            runtime.appendMessage(2);
                            runtime.resetMessageBank();
                            tell();
                            return finish(true);
                        }
                        if (player)
                        {
                            player->robberyRestrictionAt544 = 0;
                            if (player->legalScore < 0)
                            {
                                player->legalScore = 0;
                            }
                        }
                    }
                    runtime.rollStats(user());
                    runtime.editCharacterStats(true);
                    return finish(true);
                }

                std::uint32_t confirmRaceChange(std::int32_t stage)
                {
                    if (count() == 0 || runtime.sameas(word(), text::yesKeyword) == 0)
                    {
                        returnToMenu();
                        return finish(true);
                    }
                    if (stage == 0x48)
                    {
                        return offerRaceChoice(0x49);
                    }
                    say(stage == 0x46 ? text::raceChangeTimeWarning : text::sysopCannotChangeRace);
                    tell();
                    substate(stage + 1);
                    return finish(true);
                }

                std::uint32_t oldPasswordInput()
                {
                    auto *player = runtime.getPlayer(user());
                    if (!player)
                    {
                        substate(0x82);
                    }
                    // TODO: native behavior: the null-player branch does not return. The
                    // password accesses below still dereference it (004085c4..0040865d).
                    if (count() == 0 && std::strlen(player->suicidePasswordAt6E4) != 0)
                    {
                        runtime.enableEcho();
                        substate(0x82);
                        say(text::passwordNotChanged);
                        runtime.prompt(user());
                        tell();
                    }
                    else if (count() == 0 || runtime.sameas(word(), player->suicidePasswordAt6E4) != 0)
                    {
                        substate(0x85);
                        say(text::erasePrompt);
                        say(text::newPasswordPrompt);
                        tell();
                    }
                    else
                    {
                        runtime.enableEcho();
                        substate(0x82);
                        say(text::invalidPassword);
                        runtime.prompt(user());
                        tell();
                    }
                    return finish(true);
                }

                std::uint32_t newPasswordInput()
                {
                    if (count() == 0)
                    {
                        runtime.enableEcho();
                        substate(0x82);
                        say(text::passwordNotChanged);
                        runtime.prompt(user());
                        tell();
                    }
                    else if (std::strlen(word()) < 9)
                    {
                        auto *player = runtime.getPlayer(user());
                        if (!player)
                        {
                            substate(0x82);
                            say(text::passwordNotChangedMissingPlayer);
                            // Native missing-player path does not restore echo.
                        }
                        else
                        {
                            std::strcpy(player->suicidePasswordAt6E4, word());
                            substate(0x82);
                            say(text::passwordChanged);
                            runtime.enableEcho();
                            runtime.prompt(user());
                        }
                        tell();
                    }
                    else
                    {
                        say(text::passwordTooLong);
                        say(text::newPasswordPrompt);
                        tell();
                    }
                    return finish(true);
                }

                std::uint32_t suicidePasswordInput()
                {
                    const auto *player = runtime.getPlayer(user());
                    // TODO: native behavior: there is no null-player check in state 0x86.
                    if ((count() == 0 && std::strlen(player->suicidePasswordAt6E4) != 0) ||
                        (count() > 0 && runtime.sameas(word(), player->suicidePasswordAt6E4) == 0) ||
                        (count() > 0 && std::strlen(player->suicidePasswordAt6E4) == 0))
                    {
                        substate(0x82);
                        runtime.enableEcho();
                        say(text::invalidSuicidePassword);
                        runtime.prompt(user());
                        tell();
                    }
                    else
                    {
                        runtime.enableEcho();
                        if (runtime.commitSuicide(user()) == 0)
                        {
                            runtime.prompt(user());
                            tell();
                            substate(0x82);
                        }
                        else
                        {
                            substate(0x38);
                        }
                    }
                    return finish(true);
                }

                std::uint32_t confirmGangDisband()
                {
                    if (count() == 1 && choice() == 'Y')
                    {
                        auto *player = runtime.getPlayer(user());
                        if (player)
                        {
                            const auto *gang = runtime.getGang(player->gangNameAt6C8);
                            if (gang)
                            {
                                say(formatText(text::gangDisbanded, gang->displayName));
                                say(text::gangNameReserved);
                                runtime.tellGang(player->gangNameAt6C8, user());
                                runtime.removeFromGang(user(), player->gangNameAt6C8);
                                runtime.prompt(user());
                                tell();
                            }
                        }
                    }
                    else
                    {
                        say(text::gangNotDisbanded);
                        runtime.prompt(user());
                        tell();
                    }
                    substate(0x82);
                    return finish();
                }

            public:
                SessionDispatcher(SessionEntryState &value, SessionEntryRuntime &services)
                    : state(value), runtime(services)
                {
                }

                std::uint32_t run()
                {
                    runtime.diagnosticDisplay(19);
                    if (host().substateAt1C < 0x82 || !runtime.invalidGlobal())
                    {
                        host().flagsAt00 &= ~0x2000u;
                        for (int i = 0; i < runtime.globalHandlerCount(); ++i)
                        {
                            const auto result = runtime.callGlobalHandler(i);
                            if (result == -2)
                            {
                                tell();
                                return finish();
                            }
                            if (result == -1)
                            {
                                return finish();
                            }
                            if (result != 0)
                            {
                                runtime.injectCarriageReturn();
                                return finish();
                            }
                        }
                        host().flagsAt00 |= 0x2000u;
                    }
                    if (host().substateAt1C > 0x81 && runtime.hostUser(user()).pollingCallbackAt48 == 0)
                    {
                        runtime.beginPolling(user(), SessionEntryPolling::user);
                    }
                    scratch().flagsAt00 &= ~0x20u;
                    runtime.selectMessageBank(state.moduleMessageBank);
                    switch (host().substateAt1C)
                    {
                    default:
                        if (state.remoteHostEnabled != 0 && state.characterInfoEnabled != 0)
                        {
                            say(text::queryStart);
                            say(text::characterInfoKey);
                            say(text::querySeparator);
                            say(text::queryEnd);
                            tell();
                            substate(0x3c);
                            return 1; // no diagnostic/bank restoration on this native return
                        }
                        return initializeMenu();
                    case 0x3c:
                        say(text::queryResponseEnd);
                        tell();
                        runtime.restoreInput();
                        state.pendingCharacterInfo = runtime.input();
                        substate(0x3d);
                        [[fallthrough]];
                    case 0x3d:
                        return initializeMenu();
                    case 1:
                        substate(0x82);
                        [[fallthrough]];
                    case 0x82:
                    {
                        const auto result = runtime.executeInput(false);
                        runtime.diagnosticDisplay(11);
                        runtime.resetMessageBank();
                        return result;
                    }
                    case 0x0b:
                        return sysopMenuInput();
                    case 0x0c:
                        return updateFileInput();
                    case 0x0d:
                        say(text::updating);
                        tell();
                        return finish();
                    case 0x0e:
                        return cancelMaintenance(false);
                    case 0x0f:
                        return cancelMaintenance(true);
                    case 0x10:
                        say(text::checkingDeletedUsers);
                        tell();
                        return finish();
                    case 0x11:
                        return confirmUserDeletion(false);
                    case 0x12:
                        return confirmUserDeletion(true);
                    case 0x13:
                        say(text::checkingItemUsers);
                        tell();
                        return finish();
                    case 0x14:
                        say(text::nameValidationWait);
                        tell();
                        return finish();
                    case 0x15:
                        return renameInput();
                    case 0x16:
                    case 0x17:
                    case 0x18:
                        return editDefunctLimit(host().substateAt1C);
                    case 0x19:
                        return addonNumberInput();
                    case 0x1a:
                        return addonCodeInput();
                    case 0x33:
                    case 0x49:
                        return chooseRace();
                    case 0x34:
                    case 0x4a:
                        return chooseClass();
                    case 0x36:
                        return offerRaceChoice(0x33);
                    case 0x38:
                        return mainMenuInput();
                    case 0x39:
                        return helpInput();
                    case 0x3a:
                        return alignmentInput();
                    case 0x3b:
                        runtime.vacationInput();
                        return finish(true);
                    case 0x46:
                    case 0x47:
                    case 0x48:
                        return confirmRaceChange(host().substateAt1C);
                    case 0x83:
                        if (count() == 1 && choice() == 'X')
                        {
                            substate(0x82);
                            scratch().flagsAt00 &= ~1u;
                            say(text::commandInterrupted);
                            tell();
                        }
                        return finish();
                    case 0x84:
                        return oldPasswordInput();
                    case 0x85:
                        return newPasswordInput();
                    case 0x86:
                        return suicidePasswordInput();
                    case 0x87:
                        if (count() == 1 && choice() == 'X')
                        {
                            substate(0x82);
                            scratch().flagsAt00 &= ~8u;
                            say(text::reportInterrupted);
                            tell();
                        }
                        return finish();
                    case 0x88:
                        return confirmGangDisband();
                    }
                }
        };
    } // namespace

    std::uint32_t ljngame_sttrou(SessionEntryState &state, SessionEntryRuntime &runtime)
    {
        return SessionDispatcher(state, runtime).run();
    }

} // namespace wccmmud
