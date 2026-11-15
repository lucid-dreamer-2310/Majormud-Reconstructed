#include "stat_editor_form.hpp"

#include "character_stat_editor.hpp"
#include "compiled_text_messages.hpp"

#include <cctype>
#include <cstdlib>
#include <stdexcept>

namespace wccmmud::runtime
{
    namespace
    {

        // The editor's field specification as the V1.11p DLL stores it (statflds[], file offset 0x7859c), passed to
        // fsdroom() by edit_character_stats.
        constexpr std::string_view kStatFields =
            "LOCALNAME() LASTNAME() RACE CLASS BASE_STR MAX_STR TOT_STR(MIN=10, MAX=250) BASE_INT MAX_INT "
            "TOT_INT(MIN=10, MAX=250) BASE_WISDOM MAX_WISDOM TOT_WISDOM(MIN=10, MAX=250) BASE_AGIL MAX_AGIL "
            "TOT_AGIL(MIN=10, MAX=250) BASE_HEALTH MAX_HEALTH TOT_HEALTH(MIN=10, MAX=250) BASE_CHAR MAX_CHAR "
            "TOT_CHAR(MIN=10, MAX=250) HAIR_LEN(ALT=None ALT=Short ALT=Shoulder-Length ALT=Long ALT=Waist-length "
            "ALT=Ankle-Length MULTICHOICE) HAIR_COL(ALT=Black ALT=White ALT=Silver ALT=Red ALT=Brown ALT=Dark-Brown "
            "ALT=Blonde ALT=Green ALT=Blue ALT=Grey MULTICHOICE) EYE_COL(ALT=Black ALT=Crimson ALT=Yellow "
            "ALT=Pale-Blue "
            "ALT=Sea-Blue ALT=Dark-Blue ALT=Grey-Blue ALT=Slate-Grey ALT=Bright-Green ALT=Forest-Green ALT=Pale-Green "
            "ALT=Chesnut-Brown ALT=Dark-Brown ALT=Hazel ALT=Violet ALT=Lavender ALT=Golden MULTICHOICE) "
            "SAVE(ALT=SAVE ALT=EDIT ALT=QUIT MULTICHOICE)";

        // The DLL's appearance names (LJNTABLE.C hairlengths[], haircolors[], eyecolors[]), lower case as the form's
        // initial answers show them.
        constexpr std::array<std::string_view, 6> kHairLengths{
            {"none", "short", "shoulder-length", "long", "waist-length", "ankle-length"}};
        constexpr std::array<std::string_view, 10> kHairColors{
            {"black", "white", "silver", "red", "brown", "dark-brown", "blonde", "green", "blue", "grey"}};
        constexpr std::array<std::string_view, 17> kEyeColors{{"black", "crimson", "yellow", "pale-blue", "sea-blue",
                                                               "dark-blue", "grey-blue", "slate-grey", "bright-green",
                                                               "forest-green", "pale-green", "chesnut-brown",
                                                               "dark-brown", "hazel", "violet", "lavender", "golden"}};

        // fsdscb->flddat is an array of 0x24-byte fsdfld records; edit_character_stats passes the offset of a record's
        // flags byte (+0x0c).
        constexpr std::size_t kFieldRecordSize = 0x24;
        constexpr std::size_t kFieldFlagsOffset = 0x0c;

        HostDisplayCapabilities displayFor(bool fullScreen)
        {
            // usaptr->ansifl & ANSON, scnwid and scnfse for an 80 x 24 ANSI terminal.
            return fullScreen ? HostDisplayCapabilities{1, 80, 24} : HostDisplayCapabilities{};
        }

        template <typename Table> std::string tableName(const Table &table, std::uint8_t index)
        {
            return index < table.size() ? std::string(table[index]) : std::string();
        }

    } // namespace

    std::string resolveAnsiWrappers(std::string_view text)
    {
        std::string result;
        for (std::size_t index = 0; index < text.size();)
        {
            if (text.compare(index, 3, "\x1b[[") == 0)
            {
                const auto bar = text.find('|', index + 3);
                const auto end = text.find(']', index + 3);
                if (bar == std::string_view::npos || end == std::string_view::npos || bar > end)
                {
                    result.append(text.substr(index));
                    break;
                }
                result.append(text.substr(index + 3, bar - index - 3));
                index = end + 1;
            }
            else
            {
                result.push_back(text[index++]);
            }
        }
        return result;
    }

    // prf()/outprf() for the editor: native output and the form's own output share one ordered stream, as both go
    // through prfbuf under WGSERVER.
    class StatEditorForm::Output
    {
        public:
            explicit Output(FsdForm &form) : form_(form)
            {
            }

            void append(std::string_view text)
            {
                pending_ += form_.takeOutput();
                pending_ += resolveAnsiWrappers(text);
            }

            void flush()
            {
                pending_ += form_.takeOutput();
                ready_ += pending_;
                pending_.clear();
            }

            void clear()
            {
                pending_.clear();
            }

            std::string take()
            {
                flush();
                std::string result;
                result.swap(ready_);
                return result;
            }

        private:
            FsdForm &form_;
            std::string pending_;
            std::string ready_;
    };

    class StatEditorForm::Opener final : public CharacterStatEditorRuntime
    {
        public:
            Opener(StatEditorForm &editor) : editor_(editor)
            {
            }

            int currentUser() const override
            {
                return editor_.setup_.user;
            }

            void append(std::string_view text) override
            {
                editor_.output_->append(text);
            }

            void tell_user(int) override
            {
                editor_.output_->flush();
            }

            void clrprf() override
            {
                editor_.output_->clear();
            }

            bool hostControlMarkersEnabled() const override
            {
                return false;
            }

            PlayerRecord *playerForEdit(int user) override
            {
                return user == editor_.setup_.user ? editor_.setup_.player : nullptr;
            }

            const RaceRecord *raceData(std::uint16_t) override
            {
                return editor_.setup_.race;
            }

            const ClassRecord *classData(std::uint16_t) override
            {
                return editor_.setup_.characterClass;
            }

            bool hostUserAndTemporaryBufferReady() const override
            {
                return true;
            }

            bool temporaryBufferReady() const override
            {
                return true;
            }

            bool formDataAndTemporaryBufferReady() const override
            {
                return true;
            }

            bool formControlReady() const override
            {
                return true;
            }

            bool expandedTerminalSupported() const override
            {
                return editor_.setup_.fullScreen;
            }

            std::string hairLengthName(std::uint8_t index) const override
            {
                return tableName(kHairLengths, index);
            }

            std::string hairColorName(std::uint8_t index) const override
            {
                return tableName(kHairColors, index);
            }

            std::string eyeColorName(std::uint8_t index) const override
            {
                return tableName(kEyeColors, index);
            }

            void pushRaceMessageBank() override
            {
            }

            void pushClassMessageBank() override
            {
            }

            void restoreMessageBank() override
            {
            }

            void openStatForm(int message, bool expanded) override
            {
                // fsdroom(EDITCHA1 or EDTCHAN2, statflds, amode): WCCTEXT messages 6 and 7.
                editor_.form_.prepare(compiled_text::messages.at(static_cast<std::size_t>(message)), kStatFields,
                                      expanded);
            }

            void saveInitialCharacterPoints(int user, std::int16_t points) override
            {
                if (editor_.setup_.saveInitialCharacterPoints)
                {
                    editor_.setup_.saveInitialCharacterPoints(user, static_cast<std::uint16_t>(points));
                }
            }

            void applyFormFields(const std::string &fields) override
            {
                editor_.form_.setAnswers(fields);
            }

            void refreshFormBackground() override
            {
                editor_.form_.drawBackground();
            }

            void markFormFieldReadOnly(std::size_t offset) override
            {
                if (offset < kFieldFlagsOffset || (offset - kFieldFlagsOffset) % kFieldRecordSize != 0)
                {
                    throw std::logic_error("Stat form marked an offset that is not an fsdfld flags byte");
                }
                editor_.form_.fieldFlags(static_cast<int>((offset - kFieldFlagsOffset) / kFieldRecordSize)) |=
                    FsdForm::avoidField;
            }

            void startStatFormCallbacks() override
            {
                editor_.form_.begin([editor = &editor_](int field, char *answer)
                                    { return editor->verify(field, answer); });
            }

            void showCharacterPointStatus(const PlayerRecord &player, std::uint32_t pointsUsed) override
            {
                display_remaining_character_points(player, pointsUsed, displayFor(editor_.setup_.fullScreen), *this);
            }

            void stopPolling(int) override
            {
            } // The host polls no background routine for a channel in the editor.

        private:
            StatEditorForm &editor_;
    };

    class StatEditorForm::Verifier final : public CharacterStatValidationRuntime
    {
        public:
            Verifier(StatEditorForm &editor) : editor_(editor)
            {
            }

            int currentUser() const override
            {
                return editor_.setup_.user;
            }

            PlayerRecord *get_player(int user) override
            {
                return user == editor_.setup_.user ? editor_.setup_.player : nullptr;
            }

            const RaceRecord *get_race_data(std::uint32_t) override
            {
                return editor_.setup_.race;
            }

            void append(std::string_view text) override
            {
                editor_.output_->append(text);
            }

            void tell_user(int) override
            {
                editor_.output_->flush();
            }

            void clrprf() override
            {
                editor_.output_->clear();
            }

            const char *formFieldValue(const char *name) override
            {
                return editor_.form_.answerNamed(name);
            }

            void removeWhitespace(char *text) override
            {
                char *write = text;
                for (char *read = text; *read != '\0'; ++read)
                {
                    if (std::isspace(static_cast<unsigned char>(*read)) == 0)
                    {
                        *write++ = *read;
                    }
                }
                *write = '\0';
            }

            void setFormError(std::string_view text) override
            {
                editor_.form_.setError(text);
            }

            std::int32_t validateAdditionalField(int field, char *text) override
            {
                return editor_.form_.verifyAskDoneAtEnd(field, text);
            }

            bool blankLastNameAllowed() const override
            {
                return editor_.setup_.blankLastNameAllowed;
            }

            HostDisplayCapabilities displayCapabilities() const override
            {
                return displayFor(editor_.setup_.fullScreen);
            }

        private:
            StatEditorForm &editor_;
    };

    StatEditorForm::StatEditorForm(Setup setup) : setup_(std::move(setup)), output_(std::make_unique<Output>(form_))
    {
        if (!setup_.player || !setup_.race || !setup_.characterClass)
        {
            throw std::logic_error("The character editor needs its player, race and class records");
        }
    }

    StatEditorForm::~StatEditorForm() = default;

    std::string StatEditorForm::open()
    {
        Opener opener(*this);
        edit_character_stats(setup_.creating, opener);
        return output_->take();
    }

    int StatEditorForm::verify(int field, char *answer)
    {
        Verifier verifier(*this);
        return validate_character_stat_field(field, answer, verifier);
    }

    int StatEditorForm::receive(std::string_view bytes, std::string &output)
    {
        form_.receive(bytes);
        output_->flush();
        const int result = form_.cycle();
        output += output_->take();
        return result;
    }

    StatEditorForm::Answers StatEditorForm::answers()
    {
        // ljndun reads the answers by field number with fsdnan() and fsdord().
        Answers result;
        result.givenName = form_.answer(0);
        result.familyName = form_.answer(1);
        constexpr std::array<int, 6> statFields{{9, 12, 6, 18, 15, 21}}; // INT, WIL, STR, HEA, AGI, CHA
        for (std::size_t index = 0; index < statFields.size(); ++index)
        {
            result.stats[index] = static_cast<std::int16_t>(std::atol(form_.answer(statFields[index])));
        }
        result.hairLength = static_cast<std::uint8_t>(form_.ordinal(22));
        result.hairColor = static_cast<std::uint8_t>(form_.ordinal(23));
        result.eyeColor = static_cast<std::uint8_t>(form_.ordinal(24));
        return result;
    }

} // namespace wccmmud::runtime
