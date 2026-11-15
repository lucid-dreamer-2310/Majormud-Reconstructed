#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace wccmmud
{

    // Native scratch at 0049c508 is 31 bytes before the next recovered buffer.
    // Callers must keep the mirrored input within this fixed capacity, as the DLL
    // performs no bounds check.
    struct RegistrationEncodingState
    {
            std::array<char, 31> mirroredToken{};
            // Native 0049C527..0049C54E lies between the two named scratch buffers.
            // An unchecked limit-token swap can read and write its final byte.
            std::array<char, 40> mirroredToLimitScratch{};
            std::array<char, 40> limitToken{};     // native 0049c54f
            std::array<char, 20> decimalScratch{}; // native 0049c577
            std::array<char, 50> pairedToken{};    // native 0049c58b
            std::array<char, 31> alternateToken{}; // native 0049c5bd
            std::array<char, 37> featureToken{};   // native 0049c5dc
    };

    static_assert(offsetof(RegistrationEncodingState, limitToken) == 0x47);
    static_assert(offsetof(RegistrationEncodingState, featureToken) == 0xd4);

    // Recovered semantic names for FUN_00474068, FUN_004740bb and FUN_004740ee.
    // All three stop or index exactly as their byte-oriented x86 bodies do.
    void mix_adjacent_token_bytes(char *text, std::uint8_t key);
    void normalize_token_uppercase(char *text, std::uint8_t addBelowA, std::uint8_t subtractAboveZ);
    void swap_token_bytes(char *text, std::int32_t first, std::int32_t second);

    // Recovered semantic name for FUN_0047410c. The returned view aliases state
    // and is invalidated by the next call using the same state.
    std::string_view build_mirrored_registration_token(const char *input, RegistrationEncodingState &state);

    // Recovered names for FUN_00474214, FUN_00474397, FUN_0047449c and
    // FUN_004744fb. Returned views alias their corresponding state buffers.
    std::string_view build_registration_limit_token(const char *turnNumber, std::int32_t limit,
                                                    RegistrationEncodingState &state);
    // The native routine receives an additional first argument but never reads it.
    std::string_view build_paired_registration_token(const char *first, const char *second,
                                                     RegistrationEncodingState &state);
    std::string_view build_alternate_registration_token(const char *input, RegistrationEncodingState &state);
    // Returns no value unless turnNumber is exactly eight bytes and secret is ten.
    std::optional<std::string_view> build_feature_registration_token(const char *turnNumber, std::int32_t feature,
                                                                     const char *secret,
                                                                     RegistrationEncodingState &state);

} // namespace wccmmud
