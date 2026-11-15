#include "module_init_methods.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view moduleVersion = "1.11p-WG3NT (Dec 30 2005 14:20:26)";

        constexpr std::array<std::string_view, 8> vacationTurnNumbers{
            {"07356801", "21808001", "48908417", "09457921", "26974724", "76251201", "97836353", "13528001"}};

        constexpr std::string_view characterEditorDefinition =
            "LOCALNAME() LASTNAME() RACE CLASS BASE_STR MAX_STR "
            "TOT_STR(MIN=10, MAX=250) BASE_INT MAX_INT TOT_INT(MIN=10, MAX=250) "
            "BASE_WISDOM MAX_WISDOM TOT_WISDOM(MIN=10, MAX=250) BASE_AGIL "
            "MAX_AGIL TOT_AGIL(MIN=10, MAX=250) BASE_HEALTH MAX_HEALTH "
            "TOT_HEALTH(MIN=10, MAX=250) BASE_CHAR MAX_CHAR "
            "TOT_CHAR(MIN=10, MAX=250) HAIR_LEN(ALT=None ALT=Short "
            "ALT=Shoulder-Length ALT=Long ALT=Waist-length ALT=Ankle-Length "
            "MULTICHOICE) HAIR_COL(ALT=Black ALT=White ALT=Silver ALT=Red "
            "ALT=Brown ALT=Dark-Brown ALT=Blonde ALT=Green ALT=Blue ALT=Grey "
            "MULTICHOICE) EYE_COL(ALT=Black ALT=Crimson ALT=Yellow "
            "ALT=Pale-Blue ALT=Sea-Blue ALT=Dark-Blue ALT=Grey-Blue "
            "ALT=Slate-Grey ALT=Bright-Green ALT=Forest-Green ALT=Pale-Green "
            "ALT=Chesnut-Brown ALT=Dark-Brown ALT=Hazel ALT=Violet "
            "ALT=Lavender ALT=Golden MULTICHOICE) SAVE(ALT=SAVE ALT=EDIT "
            "ALT=QUIT MULTICHOICE)";

        bool hasVacationTurnNumber(const char *turnNumber)
        {
            // TODO: fix (native behavior): 00401aaa reads all eight bytes without a
            // null or length check. memcmp intentionally keeps that precondition.
            return std::any_of(vacationTurnNumbers.begin(), vacationTurnNumbers.end(),
                               [turnNumber](std::string_view candidate)
                               { return std::memcmp(turnNumber, candidate.data(), 8) == 0; });
        }

        std::string statusTitle(std::string_view version)
        {
            return std::string("MajorMUD v") + std::string(version);
        }

        std::string userLimitTitle(std::int32_t users)
        {
            return std::string("MajorMUD - ") + std::to_string(users) + " users";
        }

        void loadDataPath(ModuleInitializationState &state, ModuleInitializationRuntime &runtime)
        {
            const char *configured = runtime.stringOption(0x3e);
            if (!configured || configured[0] == '\0')
            {
                // The native sprintf format is ".\\%%s" and writes ".\\%s".
                state.dataPathFormat = ".\\%s";
            }
            else
            {
                // TODO: fix (native behavior): the DLL copies this option into a fixed
                // global without a bound and later passes it to spr as a format string.
                state.dataPathFormat = configured;
                if (state.dataPathFormat.back() == '\\')
                {
                    state.dataPathFormat += "%s";
                }
                else
                {
                    state.dataPathFormat += "\\%s";
                }
            }
            if (configured)
            {
                runtime.releaseStringOption(configured);
            }
        }

        std::uintptr_t openDataFile(ModuleInitializationState &state, ModuleInitializationRuntime &runtime,
                                    std::string_view filename, std::uint32_t recordBytes)
        {
            const auto path = runtime.formatDataPath(state.dataPathFormat, filename);
            return runtime.openDatabase(path, recordBytes, 0);
        }

        void loadBufferLimits(ModuleInitializationState &state, ModuleInitializationRuntime &runtime)
        {
            state.option35 = runtime.numericOption(0x35, 10, 20000);
            state.option36 = runtime.numericOption(0x36, 10, 2000);
            state.option36Copy = state.option36;
            state.optionStateAt482cb4 = 1;

            auto &limits = state.buffers.limits;
            limits.rooms = runtime.numericOption(0x16, 10, 0x7fff);
            limits.items = runtime.numericOption(0x17, 10, 0x7fff);
            limits.monsters = runtime.numericOption(0x18, 10, 0x7fff);
            limits.knownMonsters = runtime.numericOption(0x19, 10, 0x7fff);
            limits.spells = runtime.numericOption(0x1a, 10, 0x7fff);
            limits.races = runtime.numericOption(0x1b, 5, 0x7fff);
            limits.classes = runtime.numericOption(0x1c, 5, 0x7fff);
            limits.shops = runtime.numericOption(0x1f, 5, 0x7fff);
            limits.gangs = runtime.numericOption(0x20, 3, 0x7fff);
            limits.bankbooks = runtime.numericOption(0x1d, 5, 0x7fff);
            limits.messages = runtime.numericOption(0x1e, 5, 0x7fff);
        }

        void loadFixedDefaults(ModuleInitializationState &state)
        {
            state.newPlayerDefaults.maximumHitPoints = 20;
            state.unusedDefaultAt482ccc = 1000;
            state.newPlayerDefaults.energy = 1000;
            state.newPlayerDefaults.unknownAtBC = 125;
            state.additionalLives = 5;
            state.currencyRates = CurrencyRates{100, 100, 10, 10};
            state.newPlayerDefaults.startingRoom = 0x85c;
            state.reincarnationRoom = 0x88d;
            state.evilReincarnationRoom = 0x8e;
            state.jailRoom = 0x178;
            state.equipmentUse.category9Weapons = {100, 0x44, 0};
        }

        void allocateHostState(ModuleInitializationState &state, ModuleInitializationRuntime &runtime,
                               std::int32_t terminalCount)
        {
            const auto terminalBits = static_cast<std::uint32_t>(terminalCount);
            state.diagnosticEntries = runtime.allocateMemory(terminalBits * 0x14u, true);
            state.userRuntimeEntries = runtime.allocateMemory(terminalBits * 0xc0u, true);
            state.sharedWorkArea = runtime.allocateMemory(24000, true);

            const auto count = terminalCount > 0 ? static_cast<std::size_t>(terminalCount) : std::size_t{0};
            state.runtimeValuesAt50.assign(count, 0);
            for (std::int32_t user = 0; user < terminalCount; ++user)
            {
                runtime.storeUserRuntimeDword(state.userRuntimeEntries, user, 0x50, 0);
            }
        }

        void declareCharacterEditorAreas(ModuleInitializationRuntime &runtime)
        {
            runtime.declareVariableDataArea(runtime.formatRoomDefinition(6, characterEditorDefinition, 0));
            runtime.declareVariableDataArea(runtime.formatRoomDefinition(7, characterEditorDefinition, 0));
            runtime.declareVariableDataArea(0x7a9);
        }

        void allocateSharedBuffers(ModuleInitializationState &state, ModuleInitializationRuntime &runtime,
                                   std::int32_t terminalCount)
        {
            // Preserve every native maximum comparison, including those made
            // redundant by the earlier 0x7ec player-record size in this build.
            state.argumentBufferSize = 0x48;
            if (state.argumentBufferSize < 0x7ec)
            {
                state.argumentBufferSize = 0x7ec;
            }
            if (state.argumentBufferSize < 0x4c)
            {
                state.argumentBufferSize = 0x4c;
            }
            if (state.argumentBufferSize < 0x258)
            {
                state.argumentBufferSize = 0x258;
            }
            if (state.argumentBufferSize < 0x100)
            {
                state.argumentBufferSize = 0x100;
            }
            if (state.argumentBufferSize < 0x2f4)
            {
                state.argumentBufferSize = 0x2f4;
            }

            const auto terminalBytes = (static_cast<std::uint32_t>(terminalCount) + 1u) * 4u;
            if (state.argumentBufferSize < terminalBytes)
            {
                state.argumentBufferSize = terminalBytes;
            }
            if (state.argumentBufferSize < 500)
            {
                state.argumentBufferSize = 500;
            }

            state.argumentBuffer = runtime.allocateMemory(state.argumentBufferSize + 1u, false);
            state.playerBufferSize = 0x7ec;
            state.playerBuffer = runtime.allocateMemory(state.playerBufferSize + 1u, false);
        }

        void validateRoom(std::uint32_t &room, std::string_view message, ModuleInitializationRuntime &runtime)
        {
            if (runtime.get_room_data(room, 1))
            {
                return;
            }
            runtime.showStatus("INVALID ROOM", message);
            room = 1;
        }

    } // namespace

    // 0040242f..004024b4: preserve host/module registration order.
    void schedule_background_tasks(const ModuleSchedulerIntervals &intervals, ModuleScheduleRuntime &runtime)
    {
        runtime.scheduleHostTask(intervals.fast, ModuleScheduledTask::backgroundFast);
        runtime.scheduleModuleTask(intervals.monsterCreate, ModuleScheduledTask::backgroundMonsterCreate);
        runtime.scheduleModuleTask(intervals.other, ModuleScheduledTask::backgroundOther);
        runtime.scheduleModuleTask(intervals.slow, ModuleScheduledTask::backgroundSlow);
        runtime.scheduleModuleTask(intervals.medium, ModuleScheduledTask::backgroundMedium);
        runtime.scheduleModuleTask(intervals.energy, ModuleScheduledTask::backgroundEnergy);
        runtime.scheduleModuleTask(intervals.inactivity, ModuleScheduledTask::backgroundInactivity);
    }

    // 00401aaa. Calls and state writes remain in native order because message-bank
    // nesting, database cache selection and scheduler registration are observable.
    void init_wccmmud(ModuleInitializationState &state, ModuleInitializationRuntime &runtime)
    {
        runtime.showStatus(statusTitle(moduleVersion), "MajorMUD Allocating buffers and reading CNF");

        state.currentMinutes = packed_time_to_minutes(runtime.nowPacked());
        state.serverVersion = runtime.parseLong(runtime.serverVersionText());
        runtime.seedRandom(runtime.epochTime());

        state.vacation.configured = hasVacationTurnNumber(runtime.turnNumber());

        state.moduleDataName = runtime.moduleFilename("WCCMMUD.MDF", 0x19);
        state.gameModule = runtime.registerModule(state.moduleDataName);

        state.messageFiles.help = runtime.openMessageFile("WCCMMHLP.MCV");
        if (state.messageFiles.help == 0)
        {
            runtime.catastrophe("Cannot open WCCMMHLP.MCV!");
        }
        runtime.resetMessageFile();

        state.messageFiles.text = runtime.openMessageFile("WCCTEXT.MCV");
        if (state.messageFiles.text == 0)
        {
            runtime.catastrophe("Cannot open WCCTEXT.MCV!");
        }
        runtime.resetMessageFile();

        state.messageFiles.options = runtime.openMessageFile("WCCMMUD.MCV");
        if (state.messageFiles.options == 0)
        {
            runtime.catastrophe("Cannot open WCCMMUD.MCV!");
        }

        loadDataPath(state, runtime);
        runtime.resetMessageFile();
        runtime.setDatabaseMode(0);

        state.databases.races = openDataFile(state, runtime, "WCCRACE2.DAT", 0x07e);
        state.databases.classes = openDataFile(state, runtime, "WCCCLAS2.DAT", 0x09c);
        state.databases.users = openDataFile(state, runtime, "WCCUSER2.DAT", 0x7ec);
        state.databases.rooms = openDataFile(state, runtime, "WCCMP002.DAT", 0x608);
        state.databases.activeMonsters = openDataFile(state, runtime, "WCCACMS2.DAT", 0x190);
        state.databases.shops = openDataFile(state, runtime, "WCCSHOP2.DAT", 0x1f8);
        state.databases.items = openDataFile(state, runtime, "WCCITEM2.DAT", 0x430);
        state.databases.itemOwners = openDataFile(state, runtime, "WCCITOW2.DAT", 0x048);
        state.databases.spells = openDataFile(state, runtime, "WCCSPEL2.DAT", 0x104);
        state.databases.knownMonsters = openDataFile(state, runtime, "WCCKNMS2.DAT", 0x2f4);
        state.databases.bankbooks = openDataFile(state, runtime, "WCCBANK2.DAT", 0x04c);
        state.databases.messages = openDataFile(state, runtime, "WCCMSG2.DAT", 0x100);
        state.databases.textBlocks = openDataFile(state, runtime, "WCCTEXT2.DAT", 0x7e8);
        state.databases.gangs = openDataFile(state, runtime, "WCCGANG2.DAT", 0x100);
        state.databases.actions = openDataFile(state, runtime, "WCCACTS2.DAT", 0x3f2);

        const auto vacationProbe = runtime.formatDataPath(state.dataPathFormat, "WCCVACN2.DAT");
        if (runtime.fileExists(vacationProbe))
        {
            state.databases.vacations = openDataFile(state, runtime, "WCCVACN2.DAT", 0x6cc);
        }
        else
        {
            state.databases.vacations = 0;
        }
        state.vacation.database = state.databases.vacations;

        runtime.selectMessageFile(state.messageFiles.options);
        runtime.initReloadOptions(state.runtimeOptions, state.currencyNames, runtime.combatRoomPolicy());
        state.scheduler.other = state.runtimeOptions.backgroundOtherInterval;
        state.scheduler.slow = state.runtimeOptions.slowSchedulerInterval;
        state.scheduler.inactivity = state.runtimeOptions.inactivityInterval;

        runtime.initializeIniSettings();
        runtime.openMudLog();

        state.mainScratchPrefix = 0x780;
        state.mainScratch = runtime.allocateMemory(state.mainScratchPrefix + 0x2a0u, false);

        const char *activationCode = runtime.stringOption(3);
        if (activationCode)
        {
            state.activationCode.emplace(activationCode);
        }
        else
        {
            state.activationCode.reset();
        }
        if (runtime.activationBypassed())
        {
            // Development policy: activation passes with the stock user limit and no demo mode.
            state.activation = ActivationState{};
            runtime.showStatus("MajorMUD - Development", "Activation check bypassed by host policy");
        }
        else if (!runtime.initApplyActivation(state.activationCode ? state.activationCode->c_str() : nullptr, 0x154e,
                                              runtime.turnNumber(), state.activation, state.registrationEncoding))
        {
            runtime.catastrophe("Invalid Activation code entered!");
        }
        if (state.activation.permanentDemoMode)
        {
            runtime.showStatus("MajorMUD - Demo Mode", std::string("Expires on ") + runtime.formatDate(0x20c1));
        }

        loadBufferLimits(state, runtime);
        loadFixedDefaults(state);

        const auto terminalCount = runtime.terminalCount();
        state.buffers.limits.terminals = static_cast<std::uint16_t>(terminalCount);
        allocateHostState(state, runtime, terminalCount);

        runtime.initAllocateBuffers(state.buffers);
        init_emulation(state.emulation);
        schedule_background_tasks(state.scheduler, runtime);
        runtime.initAutocombat(state.autocombat, terminalCount > 0 ? static_cast<std::size_t>(terminalCount) : 0);

        runtime.selectMessageFile(state.messageFiles.text);
        declareCharacterEditorAreas(runtime);
        allocateSharedBuffers(state, runtime, terminalCount);
        runtime.resetMessageFile();

        state.userQuotas.assign(terminalCount > 0 ? static_cast<std::size_t>(terminalCount) : 0, 100);

        validateRoom(state.newPlayerDefaults.startingRoom, "Invalid starting room", runtime);
        validateRoom(state.reincarnationRoom, "Invalid reincarnation room", runtime);
        validateRoom(state.evilReincarnationRoom, "Invalid evil reincarnation room", runtime);
        validateRoom(state.jailRoom, "Invalid jail room", runtime);

        state.recoveryRequired = runtime.fileExists("WCCRECOV.FLG");
        runtime.loadMonsterQuickReferences();

        state.systemCycle.flags |= 1u;
        runtime.scheduleHostTask(1, ModuleScheduledTask::preloadAndGenerateBuffers);
        shuffle_mappings([&runtime] { return runtime.terminalCount(); }, state.shuffledUsers, runtime);

        runtime.writeTextFile("WCCRECOV.FLG", "w", "MajorMUD Recovery required\n");
        runtime.initializeActions();
        runtime.showStatus(userLimitTitle(state.activation.licensedUserLimit),
                           "MajorMUD Buffers allocated and CNF options verified");
        if (state.activation.trialDemoMode)
        {
            runtime.showStatus("DEMO MODE ACTIVATED", "Game play and sysop control limited");
        }

        (void)database_update_required();
        runtime.initRegisterAgent();
        state.systemCycle.callback = runtime.installMajorMudSystemCycle();
        runtime.resetMessageFile();

        runtime.initDetectSubbbs(state.subbbsSupported);
        runtime.registerTextVariable("MUDCHARINFO");

        state.systemCycle.flags |= 1u;
        runtime.preloadAndGenerateBuffers();
        runtime.generateTopList();
        runtime.buildKaiPowerCache();
        state.initialized = true;
        runtime.initVacation(state.vacation);
    }

    void ModuleInitializationRuntime::initReloadOptions(RuntimeOptionSettings &settings, CurrencyNames &names,
                                                        std::uint8_t policy)
    {
        reload_runtime_options(settings, names, policy, *this);
    }

    bool ModuleInitializationRuntime::initApplyActivation(const char *code, std::int32_t productId,
                                                          const char *turnNumber, ActivationState &activation,
                                                          RegistrationEncodingState &encoding)
    {
        return apply_activation_code(code, productId, turnNumber, activation, encoding, *this);
    }

    void ModuleInitializationRuntime::initAllocateBuffers(BufferAllocationState &buffers)
    {
        allocate_buffers(buffers, *this);
    }

    void ModuleInitializationRuntime::initRegisterAgent()
    {
        register_wccmmud_agent(*this);
    }

    void ModuleInitializationRuntime::initDetectSubbbs(bool &supported)
    {
        detect_subbbs_support(supported, *this, *this, "tcplibm.msg");
    }

    void ModuleInitializationRuntime::initVacation(VacationState &vacation)
    {
        initialize_vacation_module(vacation, *this);
    }

    void ModuleInitializationRuntime::initAutocombat(AutocombatState &autocombat, std::size_t terminalCount)
    {
        init_autocombat(autocombat, terminalCount);
    }

} // namespace wccmmud
