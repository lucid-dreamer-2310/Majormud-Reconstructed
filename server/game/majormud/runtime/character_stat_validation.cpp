#include "character_stat_validation.hpp"
#include "character_stat_editor.hpp"

#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace wccmmud::runtime
{
    namespace
    {
        class ValidationAdapter final : public CharacterStatValidationRuntime
        {
            public:
                ValidationAdapter(const RaceRecord &race, const std::array<std::int16_t, 6> &minimum,
                                  const std::array<std::int16_t, 6> &draft, std::uint16_t budget,
                                  bool blankLastNameAllowed)
                    : race_(race), blankLastNameAllowed_(blankLastNameAllowed)
                {
                    player_.raceId = race.number;
                    player_.effectiveIntellect = minimum[0];
                    player_.effectiveWillpower = minimum[1];
                    player_.effectiveStrength = minimum[2];
                    player_.effectiveHealth = minimum[3];
                    player_.effectiveAgility = minimum[4];
                    player_.effectiveCharm = minimum[5];
                    player_.characterPointsAt6FA = budget;
                    constexpr std::array<std::size_t, 6> indices{2, 0, 1, 4, 3, 5};
                    for (std::size_t i = 0; i < indices.size(); ++i)
                    {
                        values_[i] = std::to_string(draft[indices[i]]);
                    }
                }

                int currentUser() const override
                {
                    return 0;
                }

                PlayerRecord *get_player(int user) override
                {
                    return user == 0 ? &player_ : nullptr;
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return number == race_.number ? &race_ : nullptr;
                }

                const char *formFieldValue(const char *name) override
                {
                    constexpr std::array<std::string_view, 6> names{"TOT_STR",  "TOT_INT",    "TOT_WISDOM",
                                                                    "TOT_AGIL", "TOT_HEALTH", "TOT_CHAR"};
                    const auto found = std::find(names.begin(), names.end(), name);
                    if (found == names.end())
                    {
                        throw std::logic_error("Unknown native stat form field");
                    }
                    return values_[static_cast<std::size_t>(found - names.begin())].c_str();
                }

                void removeWhitespace(char *text) override
                {
                    char *out = text;
                    for (char *in = text; *in; ++in)
                    {
                        if (!std::isspace(static_cast<unsigned char>(*in)))
                        {
                            *out++ = *in;
                        }
                    }
                    *out = '\0';
                }

                void setFormError(std::string_view text) override
                {
                    error.assign(text);
                }

                bool blankLastNameAllowed() const override
                {
                    return blankLastNameAllowed_;
                }

                std::int32_t validateAdditionalField(int, char *) override
                {
                    // Supplied WG FSD.C vfyadn owns navigation/final SAVE/EDIT/QUIT.
                    // The standalone editor handles those outside this field validator.
                    return 0;
                }

                HostDisplayCapabilities displayCapabilities() const override
                {
                    return {};
                }

                // The host repaints its full CP chart after validation; do not overlay the
                // original FSD-specific in-place cursor coordinates onto that screen.
                void append(std::string_view) override
                {
                }

                void tell_user(int) override
                {
                }

                void clrprf() override
                {
                }

                std::string error;

            private:
                const RaceRecord &race_;
                PlayerRecord player_{};
                std::array<std::string, 6> values_;
                bool blankLastNameAllowed_;
        };
    } // namespace

    bool validateStatEditorField(const RaceRecord &race, const std::array<std::int16_t, 6> &minimum,
                                 const std::array<std::int16_t, 6> &draft, std::uint16_t budget, int nativeField,
                                 std::string &text, std::string &error, bool blankLastNameAllowed)
    {
        ValidationAdapter adapter(race, minimum, draft, budget, blankLastNameAllowed);
        const auto result = validate_character_stat_field(nativeField, text.data(), adapter);
        text.resize(std::char_traits<char>::length(text.c_str()));
        error = adapter.error;
        return result != -3;
    }
} // namespace wccmmud::runtime
