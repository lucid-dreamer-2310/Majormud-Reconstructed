#pragma once

#include "game_methods.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace wccmmud
{

    // Semantic owner of the globals populated from the WGServer option message
    // bank by reload__wccmmud. Names remain keyed by their option number where the
    // DLL and current data do not establish a stable game-facing meaning.
    struct RuntimeOptionSettings
    {
            std::int32_t profanityFilter = 0;          // 00482d78, option 34h
            std::int32_t option43 = 1;                 // 00482de4
            std::uint8_t sayPrefix = '.';              // 00482d14, option 21h
            std::uint8_t yellPrefix = '"';             // 00482d15, option 22h
            std::uint8_t option38 = 1;                 // 00482d88
            std::uint8_t option40 = 1;                 // 00482d99
            std::uint8_t option47 = 1;                 // 00482dcc
            std::int32_t option39 = 10;                // 00482d8c
            std::int32_t gangHouseExperienceBase = 0;  // 00482d10
            std::uint8_t option37 = 99;                // 00482d90
            std::int32_t option41 = -1;                // 00482dc8
            std::uint8_t option3a = 25;                // 00482d91
            std::uint8_t option3b = 50;                // 00482d92
            std::uint8_t option3c = 100;               // 00482d93
            std::int32_t inactivityInterval = 3600;    // 00482d94, option 3dh
            std::int32_t option44 = 12;                // 00482dd8
            std::int32_t option45 = 60;                // 00482dd0
            std::int32_t option46 = 1;                 // 00482dd4
            std::int32_t backgroundOtherInterval = 60; // 00482cac, option 13h
            std::int32_t option14 = 60;                // 00482cb0
            std::int32_t option15 = 5;                 // 00482c90
            std::int32_t normalCreditConsumption = 0;  // 00482c84, option 4
            std::int32_t exemptCreditConsumption = 60; // 00482c88, option 5
            std::int32_t freeExemptMinutes = 0;        // 00482c8c, option 6
            std::int32_t experienceLevelOffset = 1;    // 00482d08, option 25h
            std::int32_t legalScorePercent = 100;      // 00482d70, option 32h
            std::uint8_t option26Mode = 1;             // 00482d68

            // Options 27h..30h followed by 33h. Empty strings are collapsed to null.
            std::array<std::optional<std::string>, 11> nullableTextOptions{};

            // Option 23h remains allocated separately in the DLL and is copied into
            // both user-defined currency display buffers.
            std::optional<std::string> userCurrencyName;

            // Options 7, 8, 0fh, 10h, 9, 0ah, 0bh, 11h, 0ch, 0dh, 0eh in native
            // call order. Empty strings remain distinct from null values.
            std::array<std::optional<std::string>, 11> keyOptions{};

            std::int32_t topListCount = 10;          // 00482d3c, option 31h
            std::int32_t deathHealthThreshold = -10; // 00482cf0, option 24h
            std::uint8_t option3f = 1;               // 00482d98

            // This pre-existing scheduler value is not loaded by reload__wccmmud but
            // participates in its credit-consumption rescaling.
            std::int32_t slowSchedulerInterval = 30; // 00482cbc
            std::int32_t backgroundOtherMinutes = 1; // 00482cb8, derived
    };

    class RuntimeOptionSource
    {
        public:
            virtual ~RuntimeOptionSource() = default;
            virtual void beginOptionMessageBank() = 0;
            virtual std::int16_t yesNoOption(std::uint32_t option) = 0;
            virtual std::uint8_t characterOption(std::uint32_t option) = 0;
            virtual std::int32_t numericOption(std::uint32_t option, std::int32_t minimum, std::int32_t maximum) = 0;
            virtual std::uint8_t tokenOption(std::uint32_t option, std::string_view high, std::string_view medium,
                                             std::string_view low, std::string_view none,
                                             std::uint8_t defaultValue) = 0;
            // The returned pointer is copied before the next option call. Null and an
            // empty C string have different meanings for several option groups.
            virtual const char *stringOption(std::uint32_t option) = 0;
            virtual void endOptionMessageBank() = 0;
            virtual void updateTopListEditState() = 0;
    };

    // 004011ff. Reload the module-specific WGServer options and derived globals.
    void reload_runtime_options(RuntimeOptionSettings &settings, CurrencyNames &currencyNames,
                                std::uint8_t combatRoomPolicy, RuntimeOptionSource &source);

} // namespace wccmmud
