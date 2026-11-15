#pragma once

#include "registration_encoding_methods.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    class DemoPeriodRuntime
    {
        public:
            virtual ~DemoPeriodRuntime() = default;
            virtual bool acquireDemoStartDate(std::string_view requiredUserId, std::string_view applicationId,
                                              std::uint16_t &startDate) = 0;
            virtual void insertDemoStartDate(std::string_view requiredUserId, std::string_view applicationId,
                                             std::uint16_t startDate) = 0;
            virtual std::uint16_t currentPackedDate() = 0;
            virtual std::uint16_t convertPackedDate(std::uint16_t date) = 0;
            virtual void resetDemoDatabaseBlock() = 0;
            virtual void showDemoNotice(std::string_view title, std::string_view message) = 0;
    };

    // Recovered semantic name for FUN_0040b061.
    bool demo_period_active(DemoPeriodRuntime &runtime);

    struct ActivationState
    {
            std::int32_t licensedUserLimit = 0x100; // DLL 00482d34 initial value
            std::int32_t configuredUserLimit = 0;   // DLL 00482d38
            bool trialDemoMode = false;             // DLL 00479638
            bool permanentDemoMode = false;         // DLL 00479639
    };

    class ActivationRuntime : public DemoPeriodRuntime
    {
        public:
            ~ActivationRuntime() override = default;

            // Host development policy (development.bypass_activation, 2026-11-08): when true,
            // init__wccmmud treats the activation check as passed and never calls the native
            // routine. Not original behavior; the native routine stays available for comparison.
            virtual bool activationBypassed() const
            {
                return false;
            }
    };

    // Recovered semantic names for the hard-coded BBS turn-number recognizers at
    // 0040d7ca and 0040b193. The latter calls the former for a leading zero.
    bool zero_prefixed_turn_number_is_preauthorized(const char *turnNumber);
    bool turn_number_is_preauthorized(const char *turnNumber);

    // Recovered semantic name for FUN_0044f098.
    bool apply_activation_code(const char *activationCode, std::int32_t productId, const char *turnNumber,
                               ActivationState &state, RegistrationEncodingState &encoding, ActivationRuntime &runtime);

} // namespace wccmmud
