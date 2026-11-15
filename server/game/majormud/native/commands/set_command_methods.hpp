#pragma once

#include "economy_methods.hpp"
#include "persistent_info.hpp"
#include "player_methods.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace wccmmud
{

    struct SetCommandSettings
    {
            // WGServer option 0x41. A negative value disables gender changes; a
            // nonnegative value is charged in gold crowns.
            std::int32_t genderChangeGoldCost = -1;
            // WGServer character option 0x21, shown by SET TALK SLOW.
            char roomSpeechPrefix = '.';
            // WGServer yes/no option 0x3f gates retained reroll experience.
            bool keepExperienceEnabled = true;
            CurrencyRates currencyRates{};
    };

    class SetCommandRuntime : public BufferedGameOutput, public TextPrimitives, public PermanentSaveRuntime
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(std::size_t index) const = 0;
            // CUSTOM statlines truncate the parsed argument in place after rstrin.
            virtual char *mutableArgument(std::size_t index) = 0;
            virtual void rstrin() = 0;
            virtual std::int32_t atol(const char *text) = 0;
            virtual void setUserSubstate(int user, std::int32_t substate) = 0;
            virtual void configureSecureInput(char mask, std::uint8_t maximumBytes) = 0;
            virtual void setCustomStatline(int user, std::string_view text) = 0;

            // Verified child, separable so a controlled check can record it; the default calls the production method.
            virtual void savePermanentInfo(int user, bool includeExperience, GenericRecordStore &store)
            {
                save_permanent_info(user, includeExperience, store, *this);
            }
    };

    // Return values are native command-dispatch values: zero means unrecognized,
    // one means handled, and two transfers input to the suicide-password state.
    std::uint32_t cmd_set(PlayerRecord *player, GenericRecordStore &permanentStore, const CurrencyNames &currencyNames,
                          SetCommandRuntime &runtime, SetCommandSettings settings = {});

} // namespace wccmmud
