#pragma once

#include <array>
#include <cstdint>

namespace wccmmud
{

    class TextPrimitives;
    struct AddonCommandMap;
    struct MudAddonRegistry;
    struct RegistrationEncodingState;

    using IniCommandKey = std::array<char, 16>;

    // Semantic owner of the globals populated from wccmmud.ini. The fixed buffer
    // widths mirror the DLL: 100 bytes for LOGFILE and 16 bytes for every sysop
    // command key.
    struct IniSettings
    {
            std::int32_t trackLimited = 0;
            std::array<char, 100> logFile{};
            std::uint8_t expInTopGang = 0;
            std::uint8_t logSysopCommands = 1;
            std::uint8_t tournamentPlay = 0;
            std::uint8_t updateSpeed = 0;

            IniCommandKey sysMapKey{};
            IniCommandKey sysReportKey{};
            IniCommandKey sysGotoKey{};
            IniCommandKey sysLightningKey{};
            IniCommandKey sysStatusKey{};
            IniCommandKey sysResetRooms{};
            IniCommandKey sysAddLifeKey{};
            IniCommandKey sysRetrainKey{};
            IniCommandKey sysAlignmentKey{};
            IniCommandKey sysEditEvilKey{};
            IniCommandKey sysJailKey{};
            IniCommandKey sysSpeakKey{};
            IniCommandKey sysListUserKey{};
            IniCommandKey sysListLimitKey{};
            IniCommandKey sysUserInfoKey{};
            IniCommandKey sysChangeKey{};
            IniCommandKey sysTopTenKey{};
            IniCommandKey sysDisbandKey{};
            IniCommandKey sysBuffersKey{};
            IniCommandKey sysClearSuicideKey{};
            IniCommandKey sysDisableGangs{};

            std::uint32_t maximumBankBalance = 0;
            std::uint8_t enableClassChange = 0;
            std::uint8_t blankLastNameAllowed = 0;
            std::int32_t raceChangeDuration = 300;
            std::int32_t codecOfTwinks = 0;
            std::int32_t sysLogDeaths = 0;
            std::int32_t kidGloves = 0;
    };

    // Recovered semantic name for FUN_004763e4. The DLL mutates the 100-byte
    // fgets buffer while removing line endings and truncating sysop keys.
    void parse_ini_setting_line(std::array<char, 100> &line, IniSettings &settings, TextPrimitives &text);

    // Children of reload_ini_settings, separable so a check can record them.
    class IniReloadChildren
    {
        public:
            virtual ~IniReloadChildren() = default;
            virtual void parseLine(std::array<char, 100> &line, IniSettings &settings) = 0; // 004763e4
            virtual void initializeAddons() = 0;                                            // 00473ffe
            virtual bool addonIsAvailable(std::uint32_t addon) = 0;                         // 00416e53
    };

    // Recovered semantic name for FUN_004769e5. Add-on initialization and the
    // tournament license gate occur even when wccmmud.ini cannot be opened.
    void reload_ini_settings(IniSettings &settings, IniReloadChildren &children, const char *iniPath = "wccmmud.ini");
    void reload_ini_settings(IniSettings &settings, MudAddonRegistry &addons, const char *turnNumber,
                             RegistrationEncodingState &encoding, AddonCommandMap &commands, TextPrimitives &text,
                             const char *iniPath = "wccmmud.ini", const char *addonPath = "WCCADDON.SYS");

} // namespace wccmmud
