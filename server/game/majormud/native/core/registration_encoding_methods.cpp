#include "registration_encoding_methods.hpp"

#include <cstdio>
#include <cstring>

namespace wccmmud
{

    // 00474068. The counter and key arithmetic use only their low bytes. Every
    // other source byte is complemented before it is ORed into the current byte.
    void mix_adjacent_token_bytes(char *text, std::uint8_t key)
    {
        auto *cursor = reinterpret_cast<std::uint8_t *>(text);
        std::uint8_t counter = 0;
        bool useNextDirectly = true;
        while (*cursor != 0)
        {
            ++counter;
            const auto next = cursor[1];
            if (*cursor == next)
            {
                *cursor = static_cast<std::uint8_t>(*cursor + static_cast<std::uint8_t>(key - counter));
            }
            if (useNextDirectly)
            {
                if (next != 0)
                {
                    *cursor = static_cast<std::uint8_t>(*cursor | next);
                }
                useNextDirectly = false;
            }
            else
            {
                if (next != 0)
                {
                    *cursor = static_cast<std::uint8_t>(*cursor | static_cast<std::uint8_t>(~next));
                }
                useNextDirectly = true;
            }
            if (*cursor == 0)
            {
                *cursor = 0x7f;
            }
            ++cursor;
        }
    }

    // 004740bb. Repeat full passes until every nonzero byte lies in 'A'..'Z'.
    // The DLL can loop forever for unsuitable adjustment values; no guard is added.
    void normalize_token_uppercase(char *text, std::uint8_t addBelowA, std::uint8_t subtractAboveZ)
    {
        bool changed;
        do
        {
            changed = false;
            auto *cursor = reinterpret_cast<std::uint8_t *>(text);
            while (*cursor != 0)
            {
                if (*cursor < static_cast<std::uint8_t>('A'))
                {
                    changed = true;
                    *cursor = static_cast<std::uint8_t>(*cursor + addBelowA);
                }
                else if (*cursor > static_cast<std::uint8_t>('Z'))
                {
                    changed = true;
                    *cursor = static_cast<std::uint8_t>(*cursor - subtractAboveZ);
                }
                ++cursor;
            }
        } while (changed);
    }

    // 004740ee. Indices are intentionally unchecked.
    void swap_token_bytes(char *text, std::int32_t first, std::int32_t second)
    {
        const auto saved = text[first];
        text[first] = text[second];
        text[second] = saved;
    }

    // 0047410c. Copy input forward, append it in reverse, then run the fixed
    // byte transforms and truncate the shared scratch buffer at byte ten.
    std::string_view build_mirrored_registration_token(const char *input, RegistrationEncodingState &state)
    {
        auto *output = state.mirroredToken.data();
        auto *write = output;
        const char *read = input;
        while (*read != '\0')
        {
            *write++ = *read++;
        }
        while (read != input)
        {
            *write++ = *--read;
        }
        *write = '\0';

        swap_token_bytes(output, 2, 6);
        mix_adjacent_token_bytes(output, 0x15);
        normalize_token_uppercase(output, 0x0b, 7);
        output[10] = '\0';
        return {output, std::strlen(output)};
    }

    namespace
    {

        char *appendForward(char *write, const char *text)
        {
            while (*text != '\0')
            {
                *write++ = *text++;
            }
            return write;
        }

        char *appendReverse(char *write, const char *text)
        {
            const auto *cursor = text + std::strlen(text);
            while (cursor != text)
            {
                *write++ = *--cursor;
            }
            return write;
        }

        std::uint8_t subtractRegistrationOffset(std::uint8_t value, std::int32_t offset)
        {
            auto result = static_cast<std::int32_t>(value) - offset;
            if (result < 0)
            {
                result += 0xfa;
            }
            return static_cast<std::uint8_t>(result);
        }

    } // namespace

    // 00474214. Builds the ten-byte activation string compared by the native
    // activation validator for limits 4, 16, 256 and its downward search.
    std::string_view build_registration_limit_token(const char *turnNumber, std::int32_t limit,
                                                    RegistrationEncodingState &state)
    {
        auto *output = state.limitToken.data();
        const auto total = static_cast<std::uint32_t>(std::strlen(turnNumber)) + static_cast<std::uint32_t>(limit);
        std::snprintf(state.decimalScratch.data(), state.decimalScratch.size(), "%d", static_cast<std::int32_t>(total));
        std::strcpy(output, state.decimalScratch.data());
        std::strcat(output, turnNumber);
        std::strcat(output, state.decimalScratch.data());
        std::strcat(output, turnNumber);

        const auto key = static_cast<std::uint8_t>(limit);
        auto *bytes = reinterpret_cast<std::uint8_t *>(output);
        for (std::size_t index = 0; index < std::strlen(output); ++index)
        {
            auto value = bytes[index];
            if (index % 3 == 0)
            {
                value = index % 2 == 0 ? static_cast<std::uint8_t>(value * 2u)
                                       : static_cast<std::uint8_t>(static_cast<std::uint8_t>(value + key) * 2u);
            }
            else
            {
                value = static_cast<std::uint8_t>(static_cast<std::uint8_t>(value - key) * 2u);
            }
            if (value > 0x7f)
            {
                value = static_cast<std::uint8_t>(value + 0x81u);
            }
            if (value < 0x21)
            {
                value = static_cast<std::uint8_t>(value + 0x21u);
            }
            if (value == 0x7e)
            {
                value = 0x20;
            }
            bytes[index] = value;
        }

        for (std::size_t index = 0; index < 8; ++index)
        {
            const auto offset = static_cast<std::uint8_t>(turnNumber[index]) - 0x30;
            bytes[index] = subtractRegistrationOffset(bytes[index], offset);
            bytes[index + 8] = subtractRegistrationOffset(bytes[index + 8], offset);
        }

        auto length = static_cast<std::int32_t>(std::strlen(output));
        // The original passes output as the swap base. A shortened malformed
        // token can make the second index negative and reach 0049C54E. Address
        // the complete native scratch span so that this alias remains defined.
        auto *scratch = reinterpret_cast<char *>(&state);
        constexpr auto limitOffset = static_cast<std::int32_t>(offsetof(RegistrationEncodingState, limitToken));
        swap_token_bytes(scratch, limitOffset + 5, limitOffset + length - 7);
        swap_token_bytes(scratch, limitOffset + 8, limitOffset + length - 12);
        mix_adjacent_token_bytes(output, 0x0b);

        const auto decimalLength = std::strlen(state.decimalScratch.data());
        for (std::size_t index = 0; index < decimalLength; ++index)
        {
            const auto offset = static_cast<std::uint8_t>(state.decimalScratch[index]) - 0x30;
            bytes[index] = subtractRegistrationOffset(bytes[index], offset);
        }
        normalize_token_uppercase(output, 9, 9);
        output[10] = '\0';
        return {output, std::strlen(output)};
    }

    // 00474397. The DLL's first native argument is unused. The two live strings
    // are concatenated in second/first/reversed-second/reversed-first order.
    std::string_view build_paired_registration_token(const char *first, const char *second,
                                                     RegistrationEncodingState &state)
    {
        auto *output = state.pairedToken.data();
        std::memset(output, 0, state.pairedToken.size());
        auto *write = appendForward(output, second);
        write = appendForward(write, first);
        write = appendReverse(write, second);
        write = appendReverse(write, first);
        *write = '\0';

        const auto length = static_cast<std::int32_t>(std::strlen(output));
        swap_token_bytes(output, 2, length - 3);
        swap_token_bytes(output, 5, length - 8);
        swap_token_bytes(output, 8, length - 1);
        swap_token_bytes(output, 13, length - 13);
        mix_adjacent_token_bytes(output, 0x13);

        auto *destination = reinterpret_cast<std::uint8_t *>(output);
        auto *source = destination + 1;
        while (*source != 0)
        {
            *destination = static_cast<std::uint8_t>(*destination + *source);
            ++destination;
            ++source;
            if (*source != 0)
            {
                ++source;
            }
        }
        *destination = 0;
        normalize_token_uppercase(output, 4, 9);
        return {output, std::strlen(output)};
    }

    // 0047449c. Alternate fixed-constant form of the earlier mirrored builder.
    std::string_view build_alternate_registration_token(const char *input, RegistrationEncodingState &state)
    {
        auto *output = state.alternateToken.data();
        auto *write = appendForward(output, input);
        write = appendReverse(write, input);
        *write = '\0';
        swap_token_bytes(output, 1, 5);
        mix_adjacent_token_bytes(output, 0x14);
        normalize_token_uppercase(output, 0x0a, 0x0a);
        output[10] = '\0';
        return {output, std::strlen(output)};
    }

    // 004744fb. Feature-specific add-on key builder used by the room-access gate.
    std::optional<std::string_view> build_feature_registration_token(const char *turnNumber, std::int32_t feature,
                                                                     const char *secret,
                                                                     RegistrationEncodingState &state)
    {
        if (std::strlen(secret) != 10 || std::strlen(turnNumber) != 8)
        {
            return std::nullopt;
        }

        auto *output = state.featureToken.data();
        std::memset(output, 0, state.featureToken.size());
        std::array<char, 16> decimal{};
        std::snprintf(decimal.data(), decimal.size(), "%d", feature);

        auto *write = appendForward(output, turnNumber);
        write = appendForward(write, secret);
        write = appendReverse(write, turnNumber);
        write = appendReverse(write, secret);
        *write = '\0';

        auto *cursor = reinterpret_cast<std::uint8_t *>(output);
        while (*cursor != 0)
        {
            auto *digit = reinterpret_cast<const std::uint8_t *>(decimal.data());
            while (*cursor != 0 && *digit != 0)
            {
                *cursor = static_cast<std::uint8_t>(*cursor + *digit - static_cast<std::uint8_t>('0'));
                ++cursor;
                ++digit;
            }
            ++cursor; // native outer loop skips one byte between digit passes
        }

        swap_token_bytes(output, 1, 19);
        swap_token_bytes(output, 7, 18);
        if (feature == 2)
        {
            swap_token_bytes(output, 13, 27);
            mix_adjacent_token_bytes(output, 0x16);
            normalize_token_uppercase(output, 7, 7);
            output[16] = '\0';
        }
        else
        {
            swap_token_bytes(output, 3, 10);
            mix_adjacent_token_bytes(output, 0x16);
            normalize_token_uppercase(output, 7, 7);
            output[10] = '\0';
        }
        return std::string_view(output, std::strlen(output));
    }

} // namespace wccmmud
