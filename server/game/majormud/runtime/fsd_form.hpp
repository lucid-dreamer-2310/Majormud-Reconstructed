#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace wccmmud::runtime
{

    // Worldgroup 3.30 full-screen data entry for one channel: the form engine of the supplied WGSERVER FSD.C, its
    // Worldgroup glue FSDBBS.C and the ANSI keystroke translator AIN.C, ported for the standalone host. MajorMUD's
    // character editor (edit_character_stats, ljnvfy, ljndun) runs on this engine exactly as it runs on WGSERVER.
    //
    // Output that WGSERVER sends through prf() or the echo path chious() is appended to the form's output buffer in the
    // same order; the host transmits it. The host's output buffer is unbounded, so fsdoba() always reports an empty
    // buffer and fsdqoe() runs after each received run of bytes, when the echo of that run has been queued.
    class FsdForm
    {
        public:
            // Field verify results (FSD.H).
            static constexpr int verifyOk = -1;              // VFYOK: store the answer as given
            static constexpr int verifyCheck = -2;           // VFYCHK: store it if type, MIN, MAX and ALT allow
            static constexpr int verifyReject = -3;          // VFYREJ: keep the old answer and stay on the field
            static constexpr int verifyDefault = -4;         // VFYDEF: keep the old answer and move on
            static constexpr std::uint8_t avoidField = 0x80; // FFFAVD: the cursor skips the field

            // Field verify routine (fsdscb->fldvfy): the field number and the proposed answer. The routine may change
            // the answer in place, up to 80 characters.
            using Verifier = std::function<int(int field, char *answer)>;

            FsdForm() = default;
            // The session keeps pointers into its own buffers, as the original control block does.
            FsdForm(const FsdForm &) = delete;
            FsdForm &operator=(const FsdForm &) = delete;

            // fsdroom(): preprocess a template (raw message text, as getmsg() returns it) and a field specification.
            // fullScreen selects ANSI entry (fsdent) over linear entry (fsdlin).
            void prepare(std::string_view messageText, std::string_view fieldSpecification, bool fullScreen);
            // fsdapr(): install the initial answers, "NAME=value" strings each ended by NUL.
            void setAnswers(std::string_view answers);
            // fsdbkg(fsdrft()): clear the screen and draw the template with the answers filled in.
            void drawBackground();
            // fsdego(): begin the entry session.
            void begin(Verifier verifier);
            // fsdchi() for each byte of one received run, then fsdqoe() once that run's echo is queued.
            void receive(std::string_view bytes);
            // fsdsts() CYCLE handling while the session asks to be called again. Returns 0 while entry continues, 1
            // when the form was saved and -1 when it was abandoned; in both final cases goback()'s output has been
            // appended and the caller runs the when-done routine.
            int cycle();

            bool active() const
            {
                return active_;
            }

            bool fullScreen() const
            {
                return fullScreen_;
            }

            int fieldCount() const
            {
                return numfld_;
            }

            // fsdscb->flddat[field].flags.
            std::uint8_t &fieldFlags(int field);
            // fsdnan(): the current answer of a field.
            const char *answer(int field) const;
            // fsdxan(fsdscb->newans, name): the current answer of a named field, or "" when there is none.
            const char *answerNamed(const char *name);
            // fsdord(): the ordinal of a multiple-choice answer among the field's ALT= values, or -1.
            int ordinal(int field);
            // strcpy(fsdemg, text): the message the next verification step announces.
            void setError(std::string_view text);
            // vfyadn(): the factory verify routine for the ask-done-at-end scheme.
            int verifyAskDoneAtEnd(int field, char *answer);
            // Bytes queued for the terminal since the last call.
            std::string takeOutput();

        private:
            struct Field // struct fsdfld
            {
                    std::string ansgto; // ANSI command to go to the field start
                    int width = 0;      // maximum answer characters
                    int xwidth = 0;     // width including embedded punctuation
                    std::uint8_t attr = 0;
                    std::uint8_t flags = 0;
                    char fldtyp = '\0'; // '?', '$', '#' or 'Y'
                    int fspoff = 0;     // offset of the field name in the field specification
                    int tmpoff = 0;     // offset of the field in the template
                    int mbpoff = -1;    // offset of its punctuation template in mbpunc, or -1
                    int ansoff = 0;     // offset of its answer in newans
                    int anslen = 0;     // length of its answer
            };

            enum State : std::uint8_t // FSD state codes
            {
                pointAnsi = 0,      // FSDAPT
                enteringAnsi = 1,   // FSDAEN
                pointLinear = 2,    // FSDNPT
                enteringLinear = 3, // FSDNEN
                buffering = 4,      // FSDBUF
                catchingUp = 5,     // FSDSTB
                killHelp = 6,       // FSDKHP
                save = 7,           // FSDSAV
                quit = 8,           // FSDQIT
            };

            // FSD.C
            char *nextToken(char *options, const char *token, bool tokenEnd);
            char *findOption(const char *token, bool tokenEnd);
            static char *tokenEnd(char *token, bool embeddedWhite);
            void reportPreprocessError(const std::string &text);
            int scanFieldSpecifications();
            int checkOptions();
            void logTemplateField(int templateOffset, int width);
            int scanTemplate();
            int scanEmbeddedPunctuation();
            int preprocess(bool ansiScan);
            void installAnswers(const char *oldAnswers);
            void spaces(int count);
            void secretCharacters(int count);
            void displayAnswer(const char *answer, int justify);
            void showField(std::uint8_t attribute, int justify);
            void showCursorAt(int field);
            void showAnswerBuffer(int justify);
            int validField(int field) const;
            int moveField(int field, int increment, int resort) const;
            void undoEntry();
            char *checkForAlternate(bool tokenEnd);
            void gotoHelp();
            void display(char *templateText);
            void prepareEntry();
            void defaultEntry();
            void promptField();
            void enter(int initialField);
            void enterLinear();
            int checkType();
            int checkMinimum();
            int checkMaximum();
            int checkAlternates(bool report);
            int stuffAnswer();
            void alarm(bool beep);
            void announce(bool beep);
            void exitSession(State state);
            int process();
            void ansiMove(int value, char command);
            void skipLeadingPunctuation();
            void skipCharacterAndPunctuation();
            void skipToAnswerEnd();
            void exitField(int increment);
            void hopField(int field, int increment);
            void beginEntry();
            void beginAlternateEntry();
            int handleAlternate(char key);
            int handlePrintable(char key);
            void addPrintable(char key);
            int handleAnsiBackspace();
            bool bustAlternate();
            void handleLinearBackspace();
            void displayRest();
            void incoming(int key);
            void outputEmpty();
            // FSDBBS.C and the host exits
            void out(std::string_view text);           // fsdous
            void out(char character);                  // fsdouc
            void notify();                             // fsdnfy
            std::vector<char> refreshTemplate() const; // fsdrft
            // AIN.C
            int translateKey(char key); // ainchr

            // Session control block (struct fsdscb) and FSDBBS per-channel data.
            std::vector<char> fldspc_;
            std::vector<Field> flddat_;
            std::vector<char> mbpunc_;
            std::vector<char> newans_;
            Verifier fldvfy_;
            std::uint8_t crsatr_ = 0x70;
            int numfld_ = 0;
            int numtpl_ = 0;
            int mbleng_ = 0;
            int maxans_ = 0;
            int hlplen_ = 0;
            std::string hlpgto_;
            std::uint8_t hlpatr_ = 0x07;
            int hlpoff_ = 0;
            int allans_ = 0;
            State state_ = pointAnsi;
            std::array<char, 81> ansbuf_{};
            int anslen_ = 0;
            int ansptr_ = 0;
            std::array<char, 20> typahd_{};
            int ahdptr_ = 0;
            int hdlahd_ = 0;
            int entfld_ = 0;
            int crsfld_ = 0;
            int shffld_ = 0;
            char *ftmptr_ = nullptr;
            std::uint8_t flags_ = 0;
            char *scbAltptr_ = nullptr; // fsdscb->altptr
            int xitkey_ = 0;
            int chgcnt_ = 0;
            int maxy_ = 0;

            // FSD.C file globals.
            std::array<char, 80> fsdemg_{};
            std::array<char, 80> chkemg_{};
            Field *fldptr_ = nullptr;
            std::array<char, 10 + 14 + 80 + 1> pbuff_{};
            std::array<char, 10 + 14 + 80 + 1> qbuff_{};
            char *bufptr_ = pbuff_.data();
            char *altptr_ = nullptr; // chkalt()'s result
            int altcnt_ = -1;
            int fmtend_ = 0;
            int fmtbeg_ = 0;
            bool ansiScan_ = false;
            char *ppctmp_ = nullptr;
            std::array<char, 17> yesNoOptions_{};

            // FSDBBS.C per-channel data and the host side.
            std::string templateText_; // the message text fsdrft() refreshes
            bool fullScreen_ = false;
            bool active_ = false;
            bool finishing_ = false;
            bool saved_ = false;
            bool notified_ = false;
            int keyState_ = 0; // struct ainscb state
            std::string output_;
    };

} // namespace wccmmud::runtime
