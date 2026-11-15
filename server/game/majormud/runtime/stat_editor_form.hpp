#pragma once

#include "fsd_form.hpp"
#include "game_methods.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace wccmmud::runtime
{

    // MajorMUD's character editor running on the Worldgroup form engine. Native edit_character_stats (0040487d) opens
    // it with fsdroom/fsdapr/fsdbkg/fsdego, and native ljnvfy (00403574) verifies every answer, as under WGSERVER. The
    // host runs the when-done step itself from the final answers.
    class StatEditorForm
    {
        public:
            struct Setup
            {
                    int user = 0;
                    PlayerRecord *player = nullptr; // the record being edited (a draft while creating)
                    const RaceRecord *race = nullptr;
                    const ClassRecord *characterClass = nullptr;
                    bool creating = true;
                    bool blankLastNameAllowed = false;
                    // ANSI terminal of at least 80 x 23: template EDITCHA1 (full screen), otherwise EDTCHAN2 (linear).
                    bool fullScreen = true;
                    // edit_character_stats' dword_493DE0[usrnum] write of the CP the character had to spend.
                    std::function<void(int user, std::uint16_t points)> saveInitialCharacterPoints;
            };

            // Final answers, read after the form was saved.
            struct Answers
            {
                    std::string givenName;
                    std::string familyName;
                    // DAT order: intellect, willpower, strength, health, agility, charm.
                    std::array<std::int16_t, 6> stats{};
                    std::uint8_t hairLength = 0;
                    std::uint8_t hairColor = 0;
                    std::uint8_t eyeColor = 0;
            };

            explicit StatEditorForm(Setup setup);
            ~StatEditorForm();
            StatEditorForm(const StatEditorForm &) = delete;
            StatEditorForm &operator=(const StatEditorForm &) = delete;

            // Runs edit_character_stats and returns the terminal bytes it produced.
            std::string open();
            // Feeds one received run of bytes and runs the form's cycles. Appends terminal bytes to output and returns
            // 0 while entry continues, 1 when the form was saved and -1 when it was abandoned.
            int receive(std::string_view bytes, std::string &output);
            Answers answers();

            bool creating() const
            {
                return setup_.creating;
            }

        private:
            class Output;
            class Opener;
            class Verifier;
            int verify(int field, char *answer);

            Setup setup_;
            FsdForm form_;
            std::unique_ptr<Output> output_;
    };

    // Worldgroup's "\x1b[[ansi|other]" output wrapper resolved for an ANSI terminal, with no other translation.
    std::string resolveAnsiWrappers(std::string_view text);

} // namespace wccmmud::runtime
