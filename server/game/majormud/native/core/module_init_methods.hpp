#pragma once

#include "activation_methods.hpp"
#include "buffer_lifecycle.hpp"
#include "create_player_methods.hpp"
#include "equipment_methods.hpp"
#include "misc_methods.hpp"
#include "runtime_option_methods.hpp"
#include "vacation_methods.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wccmmud
{

    struct ModuleMessageHandles
    {
            std::uintptr_t help = 0;    // DLL 00479110, WCCMMHLP.MCV
            std::uintptr_t text = 0;    // DLL 0047910c, WCCTEXT.MCV
            std::uintptr_t options = 0; // DLL 00479108, WCCMMUD.MCV
    };

    struct ModuleDatabaseHandles
    {
            std::uintptr_t races = 0;          // DLL 00479114, WCCRACE2.DAT
            std::uintptr_t classes = 0;        // DLL 00479118, WCCCLAS2.DAT
            std::uintptr_t users = 0;          // DLL 0047911c, WCCUSER2.DAT
            std::uintptr_t rooms = 0;          // DLL 00479120, WCCMP002.DAT
            std::uintptr_t activeMonsters = 0; // DLL 00479138, WCCACMS2.DAT
            std::uintptr_t shops = 0;          // DLL 00479124, WCCSHOP2.DAT
            std::uintptr_t items = 0;          // DLL 00479128, WCCITEM2.DAT
            std::uintptr_t itemOwners = 0;     // DLL 0047912c, WCCITOW2.DAT
            std::uintptr_t spells = 0;         // DLL 00479130, WCCSPEL2.DAT
            std::uintptr_t knownMonsters = 0;  // DLL 00479134, WCCKNMS2.DAT
            std::uintptr_t bankbooks = 0;      // DLL 0047913c, WCCBANK2.DAT
            std::uintptr_t messages = 0;       // DLL 00479140, WCCMSG2.DAT
            std::uintptr_t textBlocks = 0;     // DLL 00479148, WCCTEXT2.DAT
            std::uintptr_t gangs = 0;          // DLL 00479144, WCCGANG2.DAT
            std::uintptr_t actions = 0;        // DLL 0047914c, WCCACTS2.DAT
            std::uintptr_t vacations = 0;      // DLL 00479150, WCCVACN2.DAT
    };

    struct ModuleSchedulerIntervals
    {
            std::int32_t monsterCreate = 5; // DLL 00482ca8
            std::int32_t other = 60;        // DLL 00482cac, reloaded as option 13h
            std::int32_t slow = 30;         // DLL 00482cbc
            std::int32_t medium = 3;        // DLL 00482cc0
            std::int32_t fast = 1;          // DLL 00482cc4
            std::int32_t energy = 5;        // DLL 00482d30
            std::int32_t inactivity = 3600; // DLL 00482d94, option 3dh
    };

    struct ModuleInitializationState
    {
            std::uint16_t currentMinutes = 0; // DLL 0047963a
            std::int32_t serverVersion = 0;   // DLL 004913f8
            std::string moduleDataName;
            std::int32_t gameModule = 0; // DLL 004913f4

            ModuleMessageHandles messageFiles{};
            ModuleDatabaseHandles databases{};
            std::string dataPathFormat;
            std::optional<std::string> activationCode;

            ActivationState activation{};
            RegistrationEncodingState registrationEncoding{};
            RuntimeOptionSettings runtimeOptions{};
            CurrencyNames currencyNames{};
            CurrencyRates currencyRates{};
            VacationState vacation{};

            // Options 35h and 36h are retained by address until consumers establish
            // stable game-facing names. The DLL copies option 36h to a second global.
            std::int32_t option35 = 0;     // DLL 00482d7c
            std::int32_t option36 = 0;     // DLL 00482d80
            std::int32_t option36Copy = 0; // DLL 00482d84
            std::int32_t optionStateAt482cb4 = 1;

            BufferAllocationState buffers{};
            NewPlayerDefaults newPlayerDefaults{};
            std::uint32_t unusedDefaultAt482ccc = 1000;
            std::uint32_t additionalLives = 5; // DLL 00482cd8
            EquipmentUseState equipmentUse{};
            std::uint32_t reincarnationRoom = 0x88d;
            std::uint32_t evilReincarnationRoom = 0x8e;
            std::uint32_t jailRoom = 0x178;

            std::uintptr_t mainScratch = 0;        // DLL 004790f8
            std::uint32_t mainScratchPrefix = 0;   // DLL 0049153c
            std::uintptr_t diagnosticEntries = 0;  // DLL 00479100
            std::uintptr_t userRuntimeEntries = 0; // DLL 00479104
            std::uintptr_t sharedWorkArea = 0;     // DLL 004790f0
            std::vector<std::uint32_t> runtimeValuesAt50;

            EmulationState emulation{};
            AutocombatState autocombat{0};
            ModuleSchedulerIntervals scheduler{};

            std::uint32_t argumentBufferSize = 0; // DLL 004790e0
            std::uintptr_t argumentBuffer = 0;    // DLL 004790d8 / arglist
            std::uint32_t playerBufferSize = 0;   // DLL 004790e4
            std::uintptr_t playerBuffer = 0;      // DLL 004790dc
            std::vector<std::uint32_t> userQuotas;
            std::vector<std::uint8_t> shuffledUsers;

            bool recoveryRequired = false; // DLL 004790d5
            bool subbbsSupported = false;
            bool initialized = false; // DLL 00479154
            SystemCycleState systemCycle{};
    };

    enum class ModuleScheduledTask : std::uint8_t
    {
        backgroundFast,
        backgroundMonsterCreate,
        backgroundOther,
        backgroundSlow,
        backgroundMedium,
        backgroundEnergy,
        backgroundInactivity,
        preloadAndGenerateBuffers,
        backgroundSaveBuffers
    };

    // Shared recovered scheduling order, usable by the full initializer and host.
    class ModuleScheduleRuntime
    {
        public:
            virtual ~ModuleScheduleRuntime() = default;
            virtual void scheduleHostTask(std::int32_t delay, ModuleScheduledTask task) = 0;
            virtual void scheduleModuleTask(std::int32_t delay, ModuleScheduledTask task) = 0;
    };

    void schedule_background_tasks(const ModuleSchedulerIntervals &intervals, ModuleScheduleRuntime &runtime);

    // Host and database boundaries used by init__wccmmud. Operations already
    // reconstructed as pure game methods are called directly by init_wccmmud;
    // large cache builders remain named callbacks until their state is unified.
    class ModuleInitializationRuntime : public ModuleScheduleRuntime,
                                        public ActivationRuntime,
                                        public RuntimeOptionSource,
                                        public BufferLifecycleRuntime,
                                        public RoomRecords,
                                        public RandomSource,
                                        public AgentRegistrar,
                                        public HostMessageCatalog,
                                        public TextPrimitives,
                                        public VacationRuntime
    {
        public:
            ~ModuleInitializationRuntime() override = default;

            virtual std::uint16_t nowPacked() = 0;
            virtual std::uint32_t epochTime() = 0;
            virtual void seedRandom(std::uint32_t seed) = 0;
            virtual const char *serverVersionText() const = 0;
            virtual std::int32_t parseLong(const char *text) = 0;
            virtual const char *turnNumber() const = 0;
            virtual std::int32_t terminalCount() const = 0;
            virtual std::uint8_t combatRoomPolicy() const = 0;

            virtual std::string moduleFilename(std::string_view filename, std::uint32_t type) = 0;
            virtual std::int32_t registerModule(std::string_view filename) = 0;
            virtual std::uintptr_t openMessageFile(std::string_view filename) = 0;
            virtual void catastrophe(std::string_view message) = 0;
            virtual void selectMessageFile(std::uintptr_t handle) = 0;
            virtual void resetMessageFile() = 0;

            // Native stgopt allocations are freed only at the call sites that do so.
            virtual void releaseStringOption(const char *value) = 0;
            // Preserve spr's treatment of the configured path as a printf format.
            virtual std::string formatDataPath(std::string_view format, std::string_view filename) = 0;
            virtual void setDatabaseMode(std::int32_t mode) = 0;
            virtual std::uintptr_t openDatabase(std::string_view path, std::uint32_t recordBytes,
                                                std::int32_t flags) = 0;
            virtual bool fileExists(std::string_view path) const = 0;

            virtual void initializeIniSettings() = 0;
            virtual void openMudLog() = 0;
            virtual std::string formatDate(std::uint32_t encodedDate) = 0;
            virtual std::uintptr_t allocateMemory(std::uint32_t bytes, bool zeroInitialize) = 0;
            virtual void storeUserRuntimeDword(std::uintptr_t base, int user, std::uint32_t offset,
                                               std::uint32_t value) = 0;

            virtual std::uintptr_t formatRoomDefinition(std::uint32_t room, std::string_view definition,
                                                        std::uint32_t flags) = 0;
            virtual void declareVariableDataArea(std::uintptr_t descriptor) = 0;

            virtual void loadMonsterQuickReferences() = 0;
            virtual void writeTextFile(std::string_view path, std::string_view mode, std::string_view text) = 0;
            virtual void initializeActions() = 0;
            virtual SystemCycleCallback installMajorMudSystemCycle() = 0;
            virtual void registerTextVariable(std::string_view name) = 0;
            virtual void preloadAndGenerateBuffers() = 0;
            virtual void generateTopList() = 0;
            virtual void buildKaiPowerCache() = 0;

            // Verified children, reached through default virtuals so a check can record them.
            virtual void initReloadOptions(RuntimeOptionSettings &settings, CurrencyNames &names, std::uint8_t policy);
            virtual bool initApplyActivation(const char *code, std::int32_t productId, const char *turnNumber,
                                             ActivationState &activation, RegistrationEncodingState &encoding);
            virtual void initAllocateBuffers(BufferAllocationState &buffers);
            virtual void initRegisterAgent();
            virtual void initDetectSubbbs(bool &supported);
            virtual void initVacation(VacationState &vacation);
            virtual void initAutocombat(AutocombatState &autocombat, std::size_t terminalCount);
    };

    // 00401aaa, exported as _init__wccmmud.
    void init_wccmmud(ModuleInitializationState &state, ModuleInitializationRuntime &runtime);

} // namespace wccmmud
