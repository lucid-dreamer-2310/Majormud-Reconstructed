#include "ini_settings_methods.hpp"

#include "addon_methods.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace wccmmud
{
    namespace
    {

        // CW3220MT.DLL _atol accumulates decimal digits in the low DWORD without
        // saturation and negates it for a leading minus; its class-table index also
        // skips even bytes of 0x80 and above before the sign.
        std::int32_t parseLong(const char *source)
        {
            auto *cursor = reinterpret_cast<const unsigned char *>(source);
            const auto isSpace = [](unsigned char ch)
            { return (ch >= 9 && ch <= 13) || ch == ' ' || (ch >= 0x80 && (ch & 1u) == 0); };
            while (isSpace(*cursor))
            {
                ++cursor;
            }
            const bool negative = *cursor == '-';
            if (*cursor == '+' || *cursor == '-')
            {
                ++cursor;
            }
            std::uint32_t bits = 0;
            while (*cursor >= '0' && *cursor <= '9')
            {
                bits = bits * 10u + static_cast<std::uint32_t>(*cursor - '0');
                ++cursor;
            }
            if (negative)
            {
                bits = 0u - bits;
            }
            return bits <= 0x7fffffffu ? static_cast<std::int32_t>(bits)
                                       : -1 - static_cast<std::int32_t>(0xffffffffu - bits);
        }

        void clearCommandKey(IniCommandKey &key)
        {
            // The DLL clears only the first byte, retaining the unused tail bytes.
            key[0] = '\0';
        }

    } // namespace

    // 004763e4. Key tests retain their native order because sameto can accept
    // abbreviated input and therefore the first matching key is observable.
    void parse_ini_setting_line(std::array<char, 100> &line, IniSettings &settings, TextPrimitives &text)
    {
        char *input = line.data();
        if (*input == '#')
        {
            return;
        }

        char *equals = std::strchr(input, '=');
        if (!equals)
        {
            return;
        }
        char *source = equals + 1;
        for (char *cursor = source; *cursor != '\0'; ++cursor)
        {
            if (*cursor == '\r' || *cursor == '\n')
            {
                *cursor = '\0';
            }
        }

        const auto matches = [&](const char *key) { return text.sameto(key, input) != 0; };
        // Native code writes a terminator at value byte 15 of the fgets buffer
        // before strcpy. With the equals sign at index 84 or later that byte lies
        // beyond the 100-byte buffer (native stack write); the value is then
        // already shorter than fifteen characters, so the write is skipped here.
        const auto copyCommandKey = [&](char *value, IniCommandKey &destination)
        {
            if (value + 15 < line.data() + line.size())
            {
                value[15] = '\0';
            }
            std::strcpy(destination.data(), value);
        };
        const auto byteValue = [&] { return static_cast<std::uint8_t>(parseLong(source)); };

        if (matches("TRACK_LIMITED"))
        {
            settings.trackLimited = parseLong(source);
        }
        else if (matches("LOGFILE"))
        {
            std::strcpy(settings.logFile.data(), source);
        }
        else if (matches("EXP_IN_TOPGANG"))
        {
            settings.expInTopGang = byteValue();
        }
        else if (matches("LOG_SYSOP_COMMANDS"))
        {
            settings.logSysopCommands = byteValue();
        }
        else if (matches("TOURNAMENT_PLAY"))
        {
            if (settings.tournamentPlay == 0)
            {
                settings.tournamentPlay = text.sameas(source, "on") != 0 ? 2 : 1;
            }
        }
        else if (matches("UPDATE_SPEED"))
        {
            settings.updateSpeed = byteValue();
        }
        else if (matches("SYS_MAP_KEY"))
        {
            copyCommandKey(source, settings.sysMapKey);
        }
        else if (matches("SYS_REPORT_KEY"))
        {
            copyCommandKey(source, settings.sysReportKey);
        }
        else if (matches("SYS_GOTO_KEY"))
        {
            copyCommandKey(source, settings.sysGotoKey);
        }
        else if (matches("SYS_LIGHTNING_KEY"))
        {
            copyCommandKey(source, settings.sysLightningKey);
        }
        else if (matches("SYS_STATUS_KEY"))
        {
            copyCommandKey(source, settings.sysStatusKey);
        }
        else if (matches("SYS_RESET_ROOMS"))
        {
            copyCommandKey(source, settings.sysResetRooms);
        }
        else if (matches("SYS_ADDLIFE_KEY"))
        {
            copyCommandKey(source, settings.sysAddLifeKey);
        }
        else if (matches("SYS_RETRAIN_KEY"))
        {
            copyCommandKey(source, settings.sysRetrainKey);
        }
        else if (matches("SYS_ALIGNMENT_KEY"))
        {
            copyCommandKey(source, settings.sysAlignmentKey);
        }
        else if (matches("SYS_EDITEVIL_KEY"))
        {
            copyCommandKey(source, settings.sysEditEvilKey);
        }
        else if (matches("SYS_JAIL_KEY"))
        {
            copyCommandKey(source, settings.sysJailKey);
        }
        else if (matches("SYS_SPEAK_KEY"))
        {
            copyCommandKey(source, settings.sysSpeakKey);
        }
        else if (matches("SYS_LISTUSER_KEY"))
        {
            copyCommandKey(source, settings.sysListUserKey);
        }
        else if (matches("SYS_LISTLIMIT_KEY"))
        {
            copyCommandKey(source, settings.sysListLimitKey);
        }
        else if (matches("SYS_USERINFO_KEY"))
        {
            copyCommandKey(source, settings.sysUserInfoKey);
        }
        else if (matches("SYS_CHANGE_KEY"))
        {
            copyCommandKey(source, settings.sysChangeKey);
        }
        else if (matches("SYS_TOPTEN_KEY"))
        {
            copyCommandKey(source, settings.sysTopTenKey);
        }
        else if (matches("SYS_DISBAND_KEY"))
        {
            copyCommandKey(source, settings.sysDisbandKey);
        }
        else if (matches("SYS_BUFFERS_KEY"))
        {
            copyCommandKey(source, settings.sysBuffersKey);
        }
        else if (matches("SYS_CLEARSUICIDE_KEY"))
        {
            copyCommandKey(source, settings.sysClearSuicideKey);
        }
        else if (matches("MAXIMUM_BANK_BALANCE"))
        {
            settings.maximumBankBalance = static_cast<std::uint32_t>(parseLong(source));
        }
        else if (matches("ENABLE_CLASS_CHANGE"))
        {
            settings.enableClassChange = byteValue();
        }
        else if (matches("BLANK_LASTNAME_ALLOWED"))
        {
            settings.blankLastNameAllowed = byteValue();
        }
        else if (matches("RACE_CHANGE_DURATION"))
        {
            settings.raceChangeDuration = parseLong(source);
            if (settings.raceChangeDuration < 1)
            {
                settings.raceChangeDuration = 1;
            }
            else if (settings.raceChangeDuration > 0x2d0)
            {
                settings.raceChangeDuration = 0x2d0;
            }
        }
        else if (matches("CODEC_OF_TWINKS"))
        {
            settings.codecOfTwinks = parseLong(source);
        }
        else if (matches("SYS_LOG_DEATHS"))
        {
            settings.sysLogDeaths = parseLong(source);
        }
        else if (matches("KID_GLOVES"))
        {
            settings.kidGloves = parseLong(source);
        }
        else if (matches("SYS_DISABLE_GANGS"))
        {
            copyCommandKey(source, settings.sysDisableGangs);
        }
    }

    // 004769e5.
    void reload_ini_settings(IniSettings &settings, IniReloadChildren &children, const char *iniPath)
    {
        std::FILE *file = std::fopen(iniPath, "rt");

        clearCommandKey(settings.sysDisableGangs);
        clearCommandKey(settings.sysResetRooms);
        std::strcpy(settings.logFile.data(), "wccmmud.log");
        clearCommandKey(settings.sysMapKey);
        clearCommandKey(settings.sysReportKey);
        clearCommandKey(settings.sysGotoKey);
        clearCommandKey(settings.sysLightningKey);
        clearCommandKey(settings.sysStatusKey);
        clearCommandKey(settings.sysAddLifeKey);
        clearCommandKey(settings.sysAlignmentKey);
        clearCommandKey(settings.sysEditEvilKey);
        clearCommandKey(settings.sysJailKey);
        clearCommandKey(settings.sysRetrainKey);
        clearCommandKey(settings.sysListUserKey);
        clearCommandKey(settings.sysListLimitKey);
        clearCommandKey(settings.sysUserInfoKey);
        clearCommandKey(settings.sysChangeKey);
        clearCommandKey(settings.sysBuffersKey);
        clearCommandKey(settings.sysTopTenKey);
        clearCommandKey(settings.sysDisbandKey);
        clearCommandKey(settings.sysClearSuicideKey);
        // TODO: fix native behavior only after compatibility work is complete.
        // 004769e5 does not clear SYS_SPEAK_KEY, so reload retains its old value.

        settings.logSysopCommands = 1;
        settings.raceChangeDuration = 300;
        settings.enableClassChange = 0;
        settings.trackLimited = 0;
        settings.expInTopGang = 0;
        settings.updateSpeed = 0;
        settings.maximumBankBalance = 0;
        settings.blankLastNameAllowed = 0;
        settings.sysLogDeaths = 0;
        // The native reload also retains tournamentPlay, codecOfTwinks, and
        // kidGloves until a matching INI line changes them.

        if (file)
        {
            std::array<char, 100> line{};
            while (!std::feof(file))
            {
                if (std::fgets(line.data(), static_cast<int>(line.size()), file))
                {
                    line[99] = '\0';
                    children.parseLine(line, settings);
                }
            }
            std::fclose(file);
        }

        children.initializeAddons();
        if (settings.tournamentPlay == 0)
        {
            settings.tournamentPlay = 1;
        }
        else if (settings.tournamentPlay == 2 && !children.addonIsAvailable(15))
        {
            settings.tournamentPlay = 1;
        }
    }

    void reload_ini_settings(IniSettings &settings, MudAddonRegistry &addons, const char *turnNumber,
                             RegistrationEncodingState &encoding, AddonCommandMap &commands, TextPrimitives &text,
                             const char *iniPath, const char *addonPath)
    {
        class Children final : public IniReloadChildren
        {
            public:
                Children(MudAddonRegistry &addons, const char *turnNumber, RegistrationEncodingState &encoding,
                         AddonCommandMap &commands, TextPrimitives &text, const char *addonPath)
                    : m_addons(addons), m_turnNumber(turnNumber), m_encoding(encoding), m_commands(commands),
                      m_text(text), m_addonPath(addonPath)
                {
                }

                void parseLine(std::array<char, 100> &line, IniSettings &settings) override
                {
                    parse_ini_setting_line(line, settings, m_text);
                }

                void initializeAddons() override
                {
                    initialize_mud_addons(m_addons);
                }

                bool addonIsAvailable(std::uint32_t addon) override
                {
                    return addon_is_available(addon, m_turnNumber, m_encoding, m_commands, m_text, m_addonPath);
                }

            private:
                MudAddonRegistry &m_addons;
                const char *m_turnNumber;
                RegistrationEncodingState &m_encoding;
                AddonCommandMap &m_commands;
                TextPrimitives &m_text;
                const char *m_addonPath;
        };

        Children children(addons, turnNumber, encoding, commands, text, addonPath);
        reload_ini_settings(settings, children, iniPath);
    }

} // namespace wccmmud
