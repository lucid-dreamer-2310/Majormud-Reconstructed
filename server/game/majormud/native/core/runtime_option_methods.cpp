#include "runtime_option_methods.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::array<std::uint32_t, 11> nullableTextOptionIds{0x27, 0x28, 0x29, 0x2a, 0x2b, 0x2c,
                                                                      0x2d, 0x2e, 0x2f, 0x30, 0x33};

        constexpr std::array<std::uint32_t, 11> keyOptionIds{0x07, 0x08, 0x0f, 0x10, 0x09, 0x0a,
                                                             0x0b, 0x11, 0x0c, 0x0d, 0x0e};

        void loadNullableTextOption(std::optional<std::string> &destination, std::uint32_t option,
                                    RuntimeOptionSource &source)
        {
            destination.reset();
            const char *value = source.stringOption(option);
            if (!value)
            {
                return;
            }
            destination.emplace(value);
            if (destination->empty())
            {
                destination.reset();
            }
        }

        void loadKeyOption(std::optional<std::string> &destination, std::uint32_t option, RuntimeOptionSource &source)
        {
            destination.reset();
            const char *value = source.stringOption(option);
            if (value)
            {
                destination.emplace(value);
            }
        }

    } // namespace

    // 004011ff. Option calls and post-processing remain in the same order as the
    // DLL because option-bank access and the final edit refresh are observable.
    void reload_runtime_options(RuntimeOptionSettings &settings, CurrencyNames &currencyNames,
                                std::uint8_t combatRoomPolicy, RuntimeOptionSource &source)
    {
        source.beginOptionMessageBank();

        settings.profanityFilter = source.yesNoOption(0x34);
        settings.option43 = source.yesNoOption(0x43);
        settings.sayPrefix = source.characterOption(0x21);
        settings.yellPrefix = source.characterOption(0x22);
        settings.option38 = static_cast<std::uint8_t>(source.yesNoOption(0x38));
        settings.option40 = static_cast<std::uint8_t>(source.yesNoOption(0x40));
        settings.option47 = static_cast<std::uint8_t>(source.yesNoOption(0x47));
        settings.option39 = source.numericOption(0x39, -1, 100);
        settings.gangHouseExperienceBase = source.numericOption(0x42, 0, 32767);

        if (combatRoomPolicy == 2)
        {
            settings.option47 = 0;
            settings.option39 = 100;
        }

        settings.option37 = static_cast<std::uint8_t>(source.numericOption(0x37, 1, 100));
        settings.option41 = source.numericOption(0x41, -1, 32000);
        settings.option3a = static_cast<std::uint8_t>(source.numericOption(0x3a, 0, 100));
        settings.option3b = static_cast<std::uint8_t>(source.numericOption(0x3b, 0, 100));
        settings.option3c = static_cast<std::uint8_t>(source.numericOption(0x3c, 0, 100));
        settings.inactivityInterval = source.numericOption(0x3d, 60, 32000);
        settings.option44 = source.numericOption(0x44, 4, 100);
        settings.option45 = source.numericOption(0x45, 15, 360);
        settings.option46 = source.numericOption(0x46, 1, 100);
        settings.backgroundOtherInterval = source.numericOption(0x13, 1, 20000);
        settings.option14 = source.numericOption(0x14, 1, 20000);
        settings.option15 = source.numericOption(0x15, 1, 32767);
        settings.normalCreditConsumption = source.numericOption(0x04, 0, 32767);
        settings.exemptCreditConsumption = source.numericOption(0x05, 0, 32767);
        settings.freeExemptMinutes = source.numericOption(0x06, 0, 1440);
        settings.experienceLevelOffset = source.numericOption(0x25, 0, 16);
        settings.legalScorePercent = source.numericOption(0x32, 0, 100);

        settings.option26Mode = source.tokenOption(0x26, "HIGH", "MEDIUM", "LOW", "NONE", 0);
        if (settings.option26Mode == 0)
        {
            settings.option26Mode = 1;
        }

        for (std::size_t index = 0; index < nullableTextOptionIds.size(); ++index)
        {
            loadNullableTextOption(settings.nullableTextOptions[index], nullableTextOptionIds[index], source);
        }

        settings.userCurrencyName.reset();
        const char *currencyName = source.stringOption(0x23);
        // TODO: fix (native behavior): 004011ff passes a null option result to
        // strcpy and uses unbounded fixed destinations. Constructing directly
        // from this pointer deliberately retains the native non-null requirement;
        // CurrencyNames uses owned strings so the adapter does not model overflow.
        settings.userCurrencyName.emplace(currencyName);
        currencyNames.singular[4] = *settings.userCurrencyName;
        currencyNames.plural[4] = *settings.userCurrencyName;

        for (std::size_t index = 0; index < keyOptionIds.size(); ++index)
        {
            loadKeyOption(settings.keyOptions[index], keyOptionIds[index], source);
        }

        settings.topListCount = source.numericOption(0x31, 10, 3000);
        settings.deathHealthThreshold = source.numericOption(0x24, -20000, 0);
        if (settings.deathHealthThreshold > 2000)
        {
            settings.deathHealthThreshold = 2000;
        }
        settings.option3f = static_cast<std::uint8_t>(source.yesNoOption(0x3f));

        // TODO: fix (native behavior): the first IDIV faults when the scheduler
        // interval is zero. An interval above 60 produces a zero scale, causing
        // the following IDIV to fault. Direct signed division retains both cases.
        const std::int32_t creditScale = 60 / settings.slowSchedulerInterval;
        settings.exemptCreditConsumption /= creditScale;

        settings.backgroundOtherInterval = (settings.backgroundOtherInterval / 60) * 60;
        if (settings.backgroundOtherInterval < 60)
        {
            settings.backgroundOtherInterval = 60;
        }

        const std::int32_t minutes = settings.backgroundOtherInterval / 60;
        const auto decremented = static_cast<std::int32_t>(static_cast<std::uint32_t>(minutes) - 1u);
        settings.backgroundOtherMinutes = decremented < 0 ? 1 : minutes;

        source.endOptionMessageBank();
        source.updateTopListEditState();
    }

} // namespace wccmmud
