#include "fsd_form.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace wccmmud::runtime
{
    namespace
    {

        // Worldgroup keystroke codes (KBDAPI.H): printable keys are their byte, others a scan code times 256.
        constexpr int keyTab = 9;
        constexpr int keyEscape = 27;
        constexpr int keyF1 = 59 * 256;
        constexpr int keyF2 = 60 * 256;
        constexpr int keyF3 = 61 * 256;
        constexpr int keyF4 = 62 * 256;
        constexpr int keyF5 = 63 * 256;
        constexpr int keyF6 = 64 * 256;
        constexpr int keyF7 = 65 * 256;
        constexpr int keyF8 = 66 * 256;
        constexpr int keyHome = 71 * 256;
        constexpr int keyEnd = 79 * 256;
        constexpr int keyUp = 72 * 256;
        constexpr int keyDown = 80 * 256;
        constexpr int keyLeft = 75 * 256;
        constexpr int keyRight = 77 * 256;
        constexpr int keyBackTab = 15 * 256;
        constexpr int keyDelete = 83 * 256;
        constexpr int keyControlEnd = 117 * 256;
        constexpr int keyControlHome = 119 * 256;
        constexpr int keyControlPageUp = 132 * 256;
        constexpr int keyControlPageDown = 118 * 256;

        constexpr int control(char letter)
        {
            return letter - 64;
        }

        constexpr int answerLength = 80;        // ANSLEN
        constexpr int nameLength = 12;          // FLDNAM
        constexpr int helpMaximum = 80;         // MAXHLP
        constexpr int screenLines = 25;         // ANSILN
        constexpr int screenColumns = 80;       // ANSIWD
        constexpr int punctuationMaximum = 200; // FSDBBS.H MBPMAX

        // fsdfld flags.
        constexpr std::uint8_t multipleChoice = 0x01; // FFFMCH
        constexpr std::uint8_t hasAlternates = 0x02;  // FFFALT
        constexpr std::uint8_t hasLimits = 0x04;      // FFFMMX
        constexpr std::uint8_t noSpaces = 0x08;       // FFFNSP
        constexpr std::uint8_t changed = 0x10;        // FFFCHG
        constexpr std::uint8_t noNegative = 0x20;     // FFFNNG
        constexpr std::uint8_t secret = 0x40;         // FFFSEC
        constexpr std::uint8_t avoid = 0x80;          // FFFAVD

        // fsdscb flags.
        constexpr std::uint8_t quickOutput = 0x01;      // FSDQOT
        constexpr std::uint8_t shuffleNeeded = 0x02;    // FSDSHN
        constexpr std::uint8_t alternateStarted = 0x04; // FSDANT
        constexpr std::uint8_t ansiSession = 0x10;      // FSDANS
        constexpr std::uint8_t ignoreAnswer = 0x20;     // FSDIGA

        // WGSFSD.MSG options as shipped: ALMMMX YES, UDWRAP YES, SECCHR '*'.
        constexpr bool alarmOnErrors = true;
        constexpr bool upDownWrap = true;
        constexpr char secretCharacter = '*';
        // Worldgroup's European-character mask; this host passes every byte.
        constexpr int europeanMask = 0xff;

        // tmpspc[] template character classes.
        enum TemplateClass
        {
            templateJunk = 0,
            templateWhite = 1,
            templateEquals = 2,
            templateSlash = 3,
            templateHelp = 4,
            templateDollar = 5,
            templatePound = 6,
            templateQuestion = 7,
        };

        constexpr int subfieldLowest = templatePound; // TMPSFD

        int templateClass(char character)
        {
            // FSD.C indexes tmpspc[] with a signed CHAR, so a CP437 byte above 0x7f reads before the table. The
            // V1.11p template's box characters all act as ordinary text in the original screen, which is what this
            // returns.
            switch (character)
            {
            case '\t':
            case '\n':
            case '\f':
            case '\r':
            case ' ':
                return templateWhite;
            case '!':
                return templateHelp;
            case '#':
                return templatePound;
            case '$':
                return templateDollar;
            case '/':
                return templateSlash;
            case '=':
                return templateEquals;
            case '?':
                return templateQuestion;
            default:
                return templateJunk;
            }
        }

        bool isSpace(char character)
        {
            return std::isspace(static_cast<unsigned char>(character)) != 0;
        }

        bool isDigit(char character)
        {
            return std::isdigit(static_cast<unsigned char>(character)) != 0;
        }

        char upper(char character)
        {
            return static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
        }

        // sameto(): is shorts the start of longs, ignoring case?
        bool sameTo(const char *shorts, const char *longs)
        {
            for (; *shorts != '\0'; ++shorts, ++longs)
            {
                if (upper(*shorts) != upper(*longs))
                {
                    return false;
                }
            }
            return true;
        }

        // alldgs(): is every character a digit?
        bool allDigits(const char *text)
        {
            for (; *text != '\0'; ++text)
            {
                if (!isDigit(*text))
                {
                    return false;
                }
            }
            return true;
        }

        int compareIgnoringCase(const char *left, const char *right)
        {
            for (;; ++left, ++right)
            {
                const int a = std::tolower(static_cast<unsigned char>(*left));
                const int b = std::tolower(static_cast<unsigned char>(*right));
                if (a != b || a == 0)
                {
                    return a - b;
                }
            }
        }

        // rmvwht(): compact out every whitespace character.
        void removeWhitespace(char *text)
        {
            char *write = text;
            for (char *read = text; *read != '\0'; ++read)
            {
                if (!isSpace(*read))
                {
                    *write++ = *read;
                }
            }
            *write = '\0';
        }

        // depad(): remove trailing whitespace and Ctrl-Z.
        void depad(char *text)
        {
            auto length = std::strlen(text);
            while (length > 0 && (isSpace(text[length - 1]) || text[length - 1] == '\x1a'))
            {
                --length;
            }
            text[length] = '\0';
        }

        char *skipWhitespace(char *text)
        {
            while (isSpace(*text))
            {
                ++text;
            }
            return text;
        }

        // stzcpy(): copy at most size-1 characters and terminate.
        void copyTerminated(char *destination, const char *source, int size)
        {
            int index = 0;
            for (; index < size - 1 && source[index] != '\0'; ++index)
            {
                destination[index] = source[index];
            }
            destination[index] = '\0';
        }

        // ibm2ans(): an IBM display attribute as an ANSI SGR sequence.
        std::string ibmToAnsi(std::uint8_t attribute)
        {
            static constexpr char colours[] = {'0', '4', '2', '6', '1', '5', '3', '7'};
            std::string result = "\x1b[0";
            if (attribute == 0x70)
            {
                result += ";7";
            }
            else
            {
                if ((attribute & 0x80) != 0)
                {
                    result += ";5";
                }
                if ((attribute & 0x08) != 0)
                {
                    result += ";1";
                }
                if (const int colour = attribute & 0x07; colour != 0)
                {
                    result += ";3";
                    result += colours[colour];
                }
                if (const int colour = (attribute & 0x70) >> 4; colour != 0x07)
                {
                    result += ";4";
                    result += colours[colour];
                }
            }
            result += 'm';
            return result;
        }

        // The cursor and attribute that WGSERVER's ANSI printf into an 80 x 25 scratch window reaches while tmpscn()
        // prints the template (curcurx(), curcury(), curatr.attrib).
        class TemplateScreen
        {
            public:
                void print(const char *text)
                {
                    for (; *text != '\0'; ++text)
                    {
                        put(*text);
                    }
                }

                int x = 0;
                int y = 0;
                std::uint8_t attribute = 0x07;

            private:
                void put(char character)
                {
                    if (escape_ == 1)
                    {
                        escape_ = character == '[' ? 2 : 0;
                        parameters_.clear();
                        return;
                    }
                    if (escape_ == 2)
                    {
                        if (isDigit(character) || character == ';')
                        {
                            parameters_.push_back(character);
                            return;
                        }
                        escape_ = 0;
                        command(character);
                        return;
                    }
                    switch (character)
                    {
                    case '\x1b':
                        escape_ = 1;
                        break;
                    case '\r':
                        x = 0;
                        break;
                    case '\n':
                        lineFeed();
                        break;
                    case '\b':
                        x = std::max(0, x - 1);
                        break;
                    default:
                        if (++x >= screenColumns)
                        {
                            x = 0;
                            lineFeed();
                        }
                        break;
                    }
                }

                void lineFeed()
                {
                    if (y < screenLines - 1)
                    {
                        ++y;
                    }
                }

                std::vector<int> numbers() const
                {
                    std::vector<int> result{0};
                    for (const char character : parameters_)
                    {
                        if (character == ';')
                        {
                            result.push_back(0);
                        }
                        else
                        {
                            result.back() = result.back() * 10 + (character - '0');
                        }
                    }
                    return result;
                }

                void command(char final)
                {
                    static constexpr std::uint8_t colours[] = {0, 4, 2, 6, 1, 5, 3, 7};
                    const auto values = numbers();
                    const int first = values.front();
                    switch (final)
                    {
                    case 'm':
                        for (const int value : values)
                        {
                            if (value == 0)
                            {
                                attribute = 0x07;
                            }
                            else if (value == 1)
                            {
                                attribute |= 0x08;
                            }
                            else if (value == 5)
                            {
                                attribute |= 0x80;
                            }
                            else if (value >= 30 && value <= 37)
                            {
                                attribute = static_cast<std::uint8_t>((attribute & ~0x07) | colours[value - 30]);
                            }
                            else if (value >= 40 && value <= 47)
                            {
                                attribute = static_cast<std::uint8_t>((attribute & ~0x70) | (colours[value - 40] << 4));
                            }
                        }
                        break;
                    case 'H':
                    case 'f':
                        y = std::clamp((first == 0 ? 1 : first) - 1, 0, screenLines - 1);
                        x = std::clamp((values.size() > 1 && values[1] != 0 ? values[1] : 1) - 1, 0, screenColumns - 1);
                        break;
                    case 'A':
                        y = std::max(0, y - std::max(first, 1));
                        break;
                    case 'B':
                        y = std::min(screenLines - 1, y + std::max(first, 1));
                        break;
                    case 'C':
                        x = std::min(screenColumns - 1, x + std::max(first, 1));
                        break;
                    case 'D':
                        x = std::max(0, x - std::max(first, 1));
                        break;
                    case 'J':
                        if (first == 2)
                        {
                            x = 0;
                            y = 0;
                        }
                        break;
                    case 's':
                        savedX_ = x;
                        savedY_ = y;
                        break;
                    case 'u':
                        x = savedX_;
                        y = savedY_;
                        break;
                    default:
                        break;
                    }
                }

                int escape_ = 0;
                std::string parameters_;
                int savedX_ = 0;
                int savedY_ = 0;
        };

    } // namespace

    // ---- Host exits (FSDBBS.C)
    // ----------------------------------------------------------------------------------------

    void FsdForm::out(std::string_view text)
    {
        output_.append(text);
    }

    void FsdForm::out(char character)
    {
        output_.push_back(character);
    }

    void FsdForm::notify()
    {
        notified_ = true;
    }

    std::vector<char> FsdForm::refreshTemplate() const
    {
        // getasc(): every CR or LF of the stored message becomes CR LF. The V1.11p templates use no text variables, so
        // xlttxv() leaves them unchanged.
        std::vector<char> result;
        result.reserve(templateText_.size() * 2 + 1);
        for (const char character : templateText_)
        {
            if (character == '\r' || character == '\n')
            {
                result.push_back('\r');
                result.push_back('\n');
            }
            else
            {
                result.push_back(character);
            }
        }
        result.push_back('\0');
        return result;
    }

    std::string FsdForm::takeOutput()
    {
        std::string result;
        result.swap(output_);
        return result;
    }

    // ---- Field specification and template preprocessing
    // ----------------------------------------------------------------

    char *FsdForm::nextToken(char *options, const char *token, bool tokenEnd)
    {
        const char first = token[0];
        const auto length = std::strlen(token);
        int index = 0;
        for (char *cursor = options; *cursor != '\0' && *cursor != ')'; ++cursor, ++index)
        {
            if (*cursor == first && sameTo(token, cursor) && (index == 0 || isSpace(cursor[-1])))
            {
                const char after = cursor[length];
                if (!tokenEnd || after == '\0' || isSpace(after) || after == ')')
                {
                    return cursor + length;
                }
            }
        }
        return nullptr;
    }

    char *FsdForm::findOption(const char *token, bool tokenEnd)
    {
        char *cursor = nullptr;
        if (fldptr_->fldtyp == 'Y')
        {
            std::memcpy(yesNoOptions_.data(), "(ALT=NO ALT=YES)", 17);
            cursor = yesNoOptions_.data();
        }
        else
        {
            cursor = fldspc_.data() + fldptr_->fspoff;
        }
        for (; *cursor != '('; ++cursor)
        {
            if (*cursor == '\0' || isSpace(*cursor))
            {
                return nullptr;
            }
        }
        return nextToken(cursor + 1, token, tokenEnd);
    }

    char *FsdForm::tokenEnd(char *token, bool embeddedWhite)
    {
        for (int index = 0; index < answerLength && *token != '\0' && *token != ')'; ++index, ++token)
        {
            if (isSpace(*token) && !embeddedWhite)
            {
                break;
            }
        }
        return token;
    }

    void FsdForm::reportPreprocessError(const std::string &text)
    {
        if (fsdemg_[0] == '\0')
        {
            copyTerminated(fsdemg_.data(), text.c_str(), static_cast<int>(fsdemg_.size()));
        }
    }

    int FsdForm::scanFieldSpecifications()
    {
        char *cursor = fldspc_.data();
        int index = 0;
        int errors = 0;
        maxans_ = 0;
        flddat_.clear();
        while (*cursor != '\0')
        {
            Field field;
            while (isSpace(*cursor))
            {
                ++cursor;
                ++index;
            }
            if (*cursor == '\0')
            {
                break;
            }
            field.fspoff = index;
            while (*cursor != '\0' && !isSpace(*cursor) && *cursor != '(')
            {
                ++cursor;
                ++index;
                ++maxans_;
            }
            maxans_ += 3; // '=', NUL and one extra
            const int length = index - field.fspoff;
            if (length > nameLength)
            {
                ++errors;
                reportPreprocessError("Field name too long");
            }
            if (*cursor == '(')
            {
                while (*cursor != '\0' && *cursor != ')')
                {
                    ++cursor;
                    ++index;
                }
                if (*cursor == ')')
                {
                    ++cursor;
                    ++index;
                }
                else
                {
                    ++errors;
                    reportPreprocessError("Field spec missing ')'");
                }
            }
            flddat_.push_back(field);
        }
        numfld_ = static_cast<int>(flddat_.size());
        return errors;
    }

    int FsdForm::checkOptions()
    {
        for (auto &field : flddat_)
        {
            fldptr_ = &field;
            field.flags = 0;
            field.fldtyp = '\0';
            if (char *value = findOption("MIN=", false); value != nullptr)
            {
                field.flags |= hasLimits;
                if (*value != '-')
                {
                    field.flags |= noNegative;
                }
            }
            if (findOption("MAX=", false) != nullptr)
            {
                field.flags |= hasLimits;
            }
            if (findOption("MULTICHOICE", true) != nullptr)
            {
                field.flags |= multipleChoice;
            }
            if (findOption("ALT=", false) != nullptr)
            {
                field.flags |= hasAlternates;
            }
            if (findOption("NOSPACES", true) != nullptr)
            {
                field.flags |= noSpaces;
            }
            if (findOption("SECRET", true) != nullptr)
            {
                field.flags |= secret;
            }
        }
        return 0;
    }

    void FsdForm::logTemplateField(int templateOffset, int width)
    {
        // tmpfld(): the screen position and attribute come from the scan's printf position.
        fldptr_->tmpoff = templateOffset;
        width = std::min(width, answerLength);
        fldptr_->xwidth = width;
        fldptr_->width = width;
        fldptr_->mbpoff = -1;
        maxans_ += width;
    }

    int FsdForm::scanTemplate()
    {
        TemplateScreen screen;
        char *supporting = ppctmp_;
        int field = 0;
        char last = '\0';
        bool subfieldMayContinue = false;
        int errors = 0;
        hlplen_ = 0;
        maxy_ = 0;
        const auto logField = [&](int templateOffset, int width)
        {
            fldptr_ = &flddat_[static_cast<std::size_t>(field)];
            if (ansiScan_)
            {
                const int y = std::min(screen.y, 98);
                const int x = std::min(screen.x, 98);
                maxy_ = std::max(maxy_, screen.y);
                char move[16];
                std::snprintf(move, sizeof(move), "\x1b[%d;%df", y + 1, x + 1);
                fldptr_->ansgto = move;
                fldptr_->attr = screen.attribute;
            }
            else
            {
                fldptr_->ansgto.clear();
                fldptr_->attr = 0x07;
            }
            logTemplateField(templateOffset, width);
        };
        const auto printSupporting = [&](char *end)
        {
            const char saved = *end;
            *end = '\0';
            screen.print(supporting);
            *end = saved;
            supporting = end;
        };
        int index = 0;
        for (char *cursor = ppctmp_; *cursor != '\0';)
        {
            const char character = *cursor;
            const int kind = templateClass(character);
            switch (kind)
            {
            case templateWhite:
                subfieldMayContinue = false;
                ++cursor;
                ++index;
                break;
            default:
                ++cursor;
                ++index;
                break;
            case templateDollar:
            case templateHelp:
            case templatePound:
            case templateQuestion:
            {
                if (cursor[1] != character)
                {
                    ++cursor;
                    ++index;
                    break;
                }
                if (ansiScan_)
                {
                    printSupporting(cursor);
                }
                int count = 0;
                for (; *cursor == character; ++cursor, ++count)
                {
                }
                if (field > 0 && kind >= subfieldLowest && subfieldMayContinue && last == character)
                {
                    Field &previous = flddat_[static_cast<std::size_t>(field - 1)];
                    previous.xwidth = index + count - previous.tmpoff;
                    previous.mbpoff = 0;
                    previous.width += count;
                    maxans_ += count;
                    if (previous.xwidth > answerLength)
                    {
                        previous.xwidth = answerLength;
                        previous.width = answerLength;
                    }
                }
                else if (kind == templateHelp)
                {
                    if (ansiScan_)
                    {
                        char move[16];
                        std::snprintf(move, sizeof(move), "\x1b[%d;%df", screen.y + 1, screen.x + 1);
                        hlpgto_ = move;
                        hlpatr_ = screen.attribute;
                    }
                    else
                    {
                        hlpgto_.clear();
                        hlpatr_ = 0x07;
                    }
                    hlplen_ = std::min(count, helpMaximum);
                    hlpoff_ = index;
                }
                else if (field < numfld_)
                {
                    logField(index, count);
                    ++field;
                    subfieldMayContinue = true;
                }
                index += count;
                last = character;
                break;
            }
            case templateSlash:
                if (index > 0 && upper(cursor[-1]) == 'Y' && upper(cursor[1]) == 'N' && field < numfld_)
                {
                    if (ansiScan_)
                    {
                        printSupporting(cursor - 1);
                    }
                    logField(index - 1, 3);
                    last = character;
                    if ((fldptr_->flags &
                         (multipleChoice | hasAlternates | hasLimits | noNegative | noSpaces | secret)) != 0)
                    {
                        ++errors;
                        reportPreprocessError("Y/N field cannot have options");
                    }
                    fldptr_->flags |= multipleChoice | hasAlternates;
                    ++field;
                }
                ++cursor;
                ++index;
                break;
            }
        }
        numtpl_ = field;
        if (ansiScan_)
        {
            screen.print(supporting);
            maxy_ = std::max(maxy_, screen.y);
        }
        return errors;
    }

    int FsdForm::scanEmbeddedPunctuation()
    {
        mbpunc_.assign(punctuationMaximum + answerLength + 1, '\0');
        char *output = mbpunc_.data();
        for (int field = 0; field < numtpl_; ++field)
        {
            Field &entry = flddat_[static_cast<std::size_t>(field)];
            const char *templateCursor = ppctmp_ + entry.tmpoff;
            const char kind = *templateCursor;
            entry.fldtyp = kind;
            if (entry.mbpoff >= 0)
            {
                entry.mbpoff = static_cast<int>(output - mbpunc_.data());
                for (int index = 0; index < entry.xwidth; ++index, ++output, ++templateCursor)
                {
                    *output = (*templateCursor == kind || kind == 'Y') ? ' ' : *templateCursor;
                }
                *output++ = '\0';
            }
        }
        mbleng_ = static_cast<int>(output - mbpunc_.data());
        return 0;
    }

    int FsdForm::preprocess(bool ansiScan)
    {
        ansiScan_ = ansiScan;
        fsdemg_[0] = '\0';
        int errors = scanFieldSpecifications();
        errors += checkOptions();
        errors += scanTemplate();
        errors += scanEmbeddedPunctuation();
        return errors;
    }

    void FsdForm::installAnswers(const char *oldAnswers)
    {
        // fsdans(): one "NAME=value" per field, in field order, each value cut to the field width.
        newans_.assign(static_cast<std::size_t>(maxans_) + 1 + static_cast<std::size_t>(numfld_) * (answerLength + 2),
                       '\0');
        char *cursor = newans_.data();
        int index = 0;
        for (auto &field : flddat_)
        {
            const char *name = fldspc_.data() + field.fspoff;
            char *nameStart = cursor;
            while (*name != '\0' && !isSpace(*name) && *name != '(')
            {
                *cursor++ = *name++;
                ++index;
            }
            *cursor = '\0';
            // fsdxan(oldans, name)
            const auto nameLength = std::strlen(nameStart);
            const char *value = "";
            for (const char *scan = oldAnswers; *scan != '\0'; scan += std::strlen(scan) + 1)
            {
                if (sameTo(nameStart, scan) && scan[nameLength] == '=')
                {
                    value = scan + nameLength + 1;
                    break;
                }
            }
            copyTerminated(cursor + 1, value, field.width + 1);
            *cursor++ = '=';
            ++index;
            field.ansoff = index;
            const int length = static_cast<int>(std::strlen(cursor));
            cursor += length + 1;
            index += length + 1;
            field.anslen = length;
        }
        *cursor = '\0';
        allans_ = index + 1;
    }

    // ---- Display
    // ------------------------------------------------------------------------------------------------------

    void FsdForm::spaces(int count)
    {
        count = std::clamp(count, 0, answerLength + 1);
        out(std::string(static_cast<std::size_t>(count), ' '));
    }

    void FsdForm::secretCharacters(int count)
    {
        while (count-- > 0)
        {
            out(secretCharacter);
        }
    }

    void FsdForm::displayAnswer(const char *answer, int justify)
    {
        const int length = static_cast<int>(std::strlen(answer));
        const int padding = fldptr_->width - length;
        const int width = fldptr_->xwidth;
        const bool hidden = (fldptr_->flags & secret) != 0;
        if (fldptr_->mbpoff >= 0)
        {
            char *buffer = bufptr_;
            const char *punctuation = mbpunc_.data() + fldptr_->mbpoff;
            fmtend_ = -1;
            fmtbeg_ = -1;
            int used = 0;
            for (int index = 0; index < width; ++index, ++punctuation)
            {
                if (*punctuation == ' ')
                {
                    if (fmtbeg_ == -1)
                    {
                        fmtbeg_ = index;
                    }
                    if (used >= length)
                    {
                        if (fmtend_ == -1)
                        {
                            fmtend_ = index;
                        }
                        if (justify == 0)
                        {
                            break;
                        }
                        *buffer++ = ' ';
                    }
                    else
                    {
                        *buffer++ = hidden ? secretCharacter : *answer++;
                    }
                    ++used;
                }
                else
                {
                    *buffer++ = *punctuation;
                }
            }
            *buffer = '\0';
            if (fmtend_ == -1)
            {
                fmtend_ = width;
            }
            if (fmtbeg_ == -1)
            {
                fmtbeg_ = width;
            }
            out(std::string_view(bufptr_));
        }
        else
        {
            if (justify == 0 || padding == 0)
            {
                hidden ? secretCharacters(length) : out(std::string_view(answer));
                fmtend_ = length;
            }
            else if (fldptr_->fldtyp == '$' && justify != -1)
            {
                spaces(padding);
                hidden ? secretCharacters(length) : out(std::string_view(answer));
                fmtend_ = width;
            }
            else
            {
                hidden ? secretCharacters(length) : out(std::string_view(answer));
                fmtend_ = length;
                spaces(padding);
            }
            fmtbeg_ = 0;
        }
    }

    void FsdForm::showField(std::uint8_t attribute, int justify)
    {
        out(fldptr_->ansgto);
        out(ibmToAnsi(attribute));
        displayAnswer(newans_.data() + fldptr_->ansoff, justify);
    }

    void FsdForm::showCursorAt(int field)
    {
        crsfld_ = field;
        shffld_ = field;
        fldptr_ = &flddat_[static_cast<std::size_t>(field)];
        showField(crsatr_, 1);
    }

    void FsdForm::showAnswerBuffer(int justify)
    {
        displayAnswer(ansbuf_.data(), justify);
        if (fldptr_->mbpoff >= 0)
        {
            ftmptr_ = mbpunc_.data() + fldptr_->mbpoff + fmtend_;
        }
    }

    int FsdForm::validField(int field) const
    {
        if (field < 0)
        {
            field = (upDownWrap && (flags_ & ansiSession) != 0) ? numtpl_ - 1 : -1;
        }
        else if (field >= numtpl_)
        {
            field = (upDownWrap && (flags_ & ansiSession) != 0) ? 0 : -1;
        }
        return field;
    }

    int FsdForm::moveField(int field, int increment, int resort) const
    {
        int candidate = validField(field);
        if (candidate == -1)
        {
            return resort;
        }
        int last = candidate;
        while ((flddat_[static_cast<std::size_t>(candidate)].flags & avoid) != 0)
        {
            candidate = validField(candidate + increment);
            if (candidate == -1 || candidate == field || candidate == last)
            {
                return resort;
            }
            last = candidate;
        }
        return candidate;
    }

    void FsdForm::undoEntry()
    {
        int count = fldptr_->mbpoff >= 0 ? static_cast<int>(ftmptr_ - (mbpunc_.data() + fldptr_->mbpoff)) : anslen_;
        while (count-- > 0)
        {
            out("\b \b");
        }
    }

    char *FsdForm::checkForAlternate(bool tokenEnd)
    {
        if (anslen_ == 0)
        {
            return nullptr;
        }
        std::strcpy(bufptr_, "ALT=");
        std::strcpy(bufptr_ + 4, ansbuf_.data());
        if (char *value = findOption(bufptr_, tokenEnd); value != nullptr)
        {
            return value - anslen_;
        }
        return nullptr;
    }

    void FsdForm::gotoHelp()
    {
        out(hlpgto_);
        out(ibmToAnsi(hlpatr_));
    }

    void FsdForm::display(char *templateText)
    {
        if (hlplen_ > 0)
        {
            std::memset(templateText + hlpoff_, ' ', static_cast<std::size_t>(hlplen_));
        }
        char *supporting = templateText;
        for (int field = 0; field < numtpl_; ++field)
        {
            fldptr_ = &flddat_[static_cast<std::size_t>(field)];
            char *start = templateText + fldptr_->tmpoff;
            const char saved = *start;
            *start = '\0';
            out(std::string_view(supporting));
            *start = saved;
            if ((fldptr_->flags & avoid) != 0)
            {
                spaces(fldptr_->xwidth);
            }
            else
            {
                displayAnswer(newans_.data() + fldptr_->ansoff, 1);
            }
            supporting = start + fldptr_->xwidth;
        }
        out(std::string_view(supporting));
    }

    void FsdForm::prepareEntry()
    {
        ansbuf_[0] = '\0';
        anslen_ = 0;
        ansptr_ = 0;
        scbAltptr_ = nullptr;
        flags_ &= static_cast<std::uint8_t>(~alternateStarted);
    }

    void FsdForm::defaultEntry()
    {
        std::strcpy(ansbuf_.data(), newans_.data() + fldptr_->ansoff);
        anslen_ = fldptr_->anslen;
        scbAltptr_ = checkForAlternate(true);
        flags_ &= static_cast<std::uint8_t>(~alternateStarted);
    }

    void FsdForm::promptField()
    {
        auto templateText = refreshTemplate();
        const auto index = static_cast<std::size_t>(fldptr_ - flddat_.data());
        int start = 0;
        if (index > 0)
        {
            start = flddat_[index - 1].tmpoff + flddat_[index - 1].xwidth;
        }
        else
        {
            out("\r\n");
        }
        templateText[static_cast<std::size_t>(fldptr_->tmpoff)] = '\0';
        out(std::string_view(templateText.data() + start));
    }

    void FsdForm::enter(int initialField)
    {
        // fsdent()
        flags_ = ansiSession;
        showCursorAt(moveField(initialField, 1, initialField));
        out(fldptr_->ansgto);
        prepareEntry();
        state_ = pointAnsi;
        chgcnt_ = 0;
    }

    void FsdForm::enterLinear()
    {
        // fsdlin()
        flags_ = 0;
        crsfld_ = moveField(0, 1, 0);
        fldptr_ = &flddat_[static_cast<std::size_t>(crsfld_)];
        promptField();
        defaultEntry();
        ansptr_ = anslen_;
        showAnswerBuffer(0);
        state_ = pointLinear;
        chgcnt_ = 0;
    }

    // ---- Verification
    // -------------------------------------------------------------------------------------------------

    int FsdForm::checkType()
    {
        switch (fldptr_->fldtyp)
        {
        case 'Y':
        case '?':
            return (fldptr_->flags & multipleChoice) == 0 &&
                   ((fldptr_->flags & noSpaces) == 0 || std::strchr(bufptr_, ' ') == nullptr);
        case '#':
            return allDigits(bufptr_);
        case '$':
        {
            const char *cursor = bufptr_;
            if (*cursor == '-')
            {
                ++cursor;
            }
            return std::strlen(cursor) > 0 && allDigits(cursor);
        }
        default:
            return 1;
        }
    }

    int FsdForm::checkMinimum()
    {
        char *value = nullptr;
        if ((fldptr_->flags & hasLimits) == 0 || (value = findOption("MIN=", false)) == nullptr)
        {
            return 1;
        }
        char *end = tokenEnd(value, false);
        const char saved = *end;
        *end = '\0';
        int result = 1;
        switch (fldptr_->fldtyp)
        {
        case '?':
            if (allDigits(value) && std::strlen(value) <= 2 && std::atoi(value) <= fldptr_->width)
            {
                const int minimum = std::atoi(value);
                result = static_cast<int>(std::strlen(bufptr_)) >= minimum;
                if (result == 0)
                {
                    std::snprintf(chkemg_.data(), chkemg_.size(), "Enter at least %d character(s)", minimum);
                }
                break;
            }
            [[fallthrough]];
        case '#':
            result = compareIgnoringCase(value, bufptr_) <= 0;
            if (result == 0)
            {
                std::snprintf(chkemg_.data(), chkemg_.size(), "Enter at least \"%.*s\"", helpMaximum - 17, value);
            }
            break;
        case '$':
        {
            long limit = 0;
            long number = 0;
            std::sscanf(value, "%ld", &limit);
            std::sscanf(bufptr_, "%ld", &number);
            result = limit <= number;
            if (result == 0)
            {
                std::snprintf(chkemg_.data(), chkemg_.size(), "Enter at least %ld", limit);
            }
            break;
        }
        default:
            break;
        }
        *end = saved;
        return result;
    }

    int FsdForm::checkMaximum()
    {
        char *value = nullptr;
        if ((fldptr_->flags & hasLimits) == 0 || (value = findOption("MAX=", false)) == nullptr)
        {
            return 1;
        }
        char *end = tokenEnd(value, false);
        const char saved = *end;
        *end = '\0';
        int result = 1;
        switch (fldptr_->fldtyp)
        {
        case '?':
        case '#':
            result = compareIgnoringCase(value, bufptr_) >= 0;
            if (result == 0)
            {
                std::snprintf(chkemg_.data(), chkemg_.size(), "Enter no higher than \"%.*s\"", helpMaximum - 23, value);
            }
            break;
        case '$':
        {
            long limit = 0;
            long number = 0;
            std::sscanf(value, "%ld", &limit);
            std::sscanf(bufptr_, "%ld", &number);
            result = number <= limit;
            if (result == 0)
            {
                std::snprintf(chkemg_.data(), chkemg_.size(), "Enter no higher than %ld", limit);
            }
            break;
        }
        default:
            break;
        }
        *end = saved;
        return result;
    }

    int FsdForm::checkAlternates(bool report)
    {
        char *value = nullptr;
        if ((fldptr_->flags & hasAlternates) == 0 || (value = findOption("ALT=", false)) == nullptr)
        {
            return 0;
        }
        removeWhitespace(bufptr_);
        const char first = upper(bufptr_[0]);
        altcnt_ = -1;
        altptr_ = nullptr;
        int found = 0;
        int ordinal = 0;
        std::array<char, answerLength + 1> chosen{};
        std::string choices;
        int choicesLength = 0;
        int choicesMaximum = 0;
        bool full = false;
        if (report)
        {
            choices = "Choices:  ";
            choicesLength = static_cast<int>(choices.size());
            choicesMaximum = (flags_ & ansiSession) != 0 ? hlplen_ : helpMaximum;
        }
        char *end = nullptr;
        do
        {
            end = tokenEnd(value, false);
            const char saved = *end;
            *end = '\0';
            if (sameTo(bufptr_, value))
            {
                if (first == upper(*value))
                {
                    if (found == 0)
                    {
                        altptr_ = value;
                        altcnt_ = ordinal;
                    }
                    copyTerminated(chosen.data(), value, static_cast<int>(chosen.size()));
                    ++found;
                }
                if (report && !full)
                {
                    if ((choicesLength += static_cast<int>(std::strlen(value)) + 2) <= choicesMaximum - 3)
                    {
                        choices += value;
                        choices += "  ";
                    }
                    else
                    {
                        choices += "...";
                        full = true;
                    }
                }
            }
            *end = saved;
            ++ordinal;
        } while ((value = nextToken(end, "ALT=", false)) != nullptr);
        if (found == 1)
        {
            std::strcpy(bufptr_, chosen.data());
            if (report)
            {
                chkemg_[0] = '\0';
            }
        }
        else if (report && (fldptr_->flags & multipleChoice) != 0)
        {
            copyTerminated(chkemg_.data(), choices.c_str(), static_cast<int>(chkemg_.size()));
        }
        return found;
    }

    int FsdForm::stuffAnswer()
    {
        // stfans(): replace the field's answer in newans and shift the later answers.
        const int length = static_cast<int>(std::strlen(bufptr_));
        const int oldLength = fldptr_->anslen;
        const int left = fldptr_->ansoff;
        const int right = allans_ - left - oldLength;
        const int result = (length != fldptr_->anslen || std::strcmp(bufptr_, newans_.data() + left) != 0) ? 1 : 0;
        const auto needed = static_cast<std::size_t>(left + length + right) + 1;
        if (needed > newans_.size())
        {
            newans_.resize(needed, '\0');
        }
        std::memmove(newans_.data() + left + length, newans_.data() + left + oldLength,
                     static_cast<std::size_t>(right));
        std::memmove(newans_.data() + left, bufptr_, static_cast<std::size_t>(length));
        fldptr_->anslen = length;
        for (Field *later = flddat_.data() + numfld_ - 1; later != fldptr_; --later)
        {
            later->ansoff += length - oldLength;
        }
        allans_ += length - oldLength;
        return result;
    }

    void FsdForm::alarm(bool beep)
    {
        if (alarmOnErrors && beep)
        {
            out('\a');
        }
    }

    void FsdForm::announce(bool beep)
    {
        if ((flags_ & ansiSession) != 0)
        {
            if (hlplen_ > 0)
            {
                gotoHelp();
                if (static_cast<int>(std::strlen(fsdemg_.data())) > hlplen_)
                {
                    fsdemg_[static_cast<std::size_t>(hlplen_)] = '\0';
                }
                out(std::string_view(fsdemg_.data()));
                alarm(beep);
                state_ = killHelp;
            }
            else
            {
                alarm(beep);
            }
        }
        else
        {
            out("\r\n\r\n");
            out(std::string_view(fsdemg_.data()));
            alarm(beep);
            out("\r\n");
        }
    }

    void FsdForm::exitSession(State state)
    {
        if ((flags_ & ansiSession) == 0)
        {
            out("\r\n");
        }
        state_ = state;
        notify();
    }

    int FsdForm::process()
    {
        // fsdprc()
        switch (state_)
        {
        case buffering:
        {
            fldptr_ = &flddat_[static_cast<std::size_t>(entfld_)];
            std::strcpy(bufptr_, ansbuf_.data());
            depad(bufptr_);
            if (fldptr_->fldtyp == '#' || fldptr_->fldtyp == '$')
            {
                std::memmove(bufptr_, skipWhitespace(bufptr_), std::strlen(skipWhitespace(bufptr_)) + 1);
            }
            fsdemg_[0] = '\0';
            int verdict = verifyCheck;
            if ((flags_ & ignoreAnswer) != 0)
            {
                flags_ &= static_cast<std::uint8_t>(~ignoreAnswer);
                verdict = verifyDefault;
            }
            else if (fldvfy_)
            {
                verdict = fldvfy_(entfld_, bufptr_);
            }
            int field = crsfld_;
            fldptr_ = &flddat_[static_cast<std::size_t>(entfld_)];
            bool over = state_ != buffering;
            bool reprompt = field != entfld_;
            int delta = 0;
            switch (verdict)
            {
            case verifyOk:
                delta = stuffAnswer();
                break;
            case verifyCheck:
                chkemg_[0] = '\0';
                if ((checkType() && checkMinimum() && checkMaximum()) || checkAlternates(true) == 1)
                {
                    delta = stuffAnswer();
                    break;
                }
                if (chkemg_[0] != '\0')
                {
                    std::strcpy(fsdemg_.data(), chkemg_.data());
                }
                verdict = verifyReject;
                [[fallthrough]];
            case verifyReject:
                field = entfld_;
                if (fsdemg_[0] != '\0')
                {
                    announce(true);
                    reprompt = true;
                }
                else
                {
                    alarm(true);
                    if ((flags_ & ansiSession) == 0)
                    {
                        undoEntry();
                    }
                }
                break;
            default:
                break;
            }
            if (delta != 0)
            {
                fldptr_->flags |= changed;
            }
            if (!over && delta != 0 && chgcnt_ < 255)
            {
                ++chgcnt_;
            }
            if (verdict != verifyReject)
            {
                if (fsdemg_[0] != '\0')
                {
                    announce(false);
                    reprompt = true;
                }
                switch (xitkey_)
                {
                case control('O'):
                case keyEscape:
                    exitSession(quit);
                    over = true;
                    break;
                case control('G'):
                    exitSession(save);
                    over = true;
                    break;
                default:
                    break;
                }
            }
            const int direction = (0 < field && field < entfld_) ? -1 : 1;
            field = moveField(field, direction, entfld_);
            if ((flags_ & ansiSession) != 0)
            {
                if (field != entfld_ || over)
                {
                    showField(fldptr_->attr, 1); // turn off the old entry field
                }
                if (!over)
                {
                    showCursorAt(field);
                    out(fldptr_->ansgto);
                    prepareEntry();
                }
            }
            else if (!over)
            {
                if (0 <= field && field < numtpl_)
                {
                    crsfld_ = field;
                    fldptr_ = &flddat_[static_cast<std::size_t>(crsfld_)];
                    if (reprompt)
                    {
                        promptField();
                    }
                    defaultEntry();
                    ansptr_ = anslen_;
                    showAnswerBuffer(0);
                }
                else
                {
                    exitSession(save); // linear entry does not wrap
                }
            }
            if (state_ == buffering)
            {
                hdlahd_ = 0;
                state_ = catchingUp;
                notify();
            }
            break;
        }
        case catchingUp:
            if (ahdptr_ > hdlahd_)
            {
                // fsdpch() is empty: keys typed while a field was being verified are dropped.
                hdlahd_ = ahdptr_;
                notify();
            }
            else
            {
                state_ = (flags_ & ansiSession) != 0 ? pointAnsi : pointLinear;
            }
            break;
        case save:
            return 1;
        case quit:
            return -1;
        default:
            break;
        }
        return 0;
    }

    // ---- Keystroke handling
    // -------------------------------------------------------------------------------------------

    void FsdForm::ansiMove(int value, char command)
    {
        if (value > 0 && value < 100)
        {
            out("\x1b[");
            if (value > 1)
            {
                if (value > 9)
                {
                    out(static_cast<char>(value / 10 + '0'));
                }
                out(static_cast<char>(value % 10 + '0'));
            }
            out(command);
        }
    }

    void FsdForm::skipLeadingPunctuation()
    {
        if (fldptr_->mbpoff >= 0)
        {
            ftmptr_ = mbpunc_.data() + fldptr_->mbpoff;
            for (char character = *ftmptr_; character != ' ' && character != '\0'; character = *++ftmptr_)
            {
                out(character);
            }
        }
    }

    void FsdForm::skipCharacterAndPunctuation()
    {
        out((fldptr_->flags & secret) != 0 ? secretCharacter : ansbuf_[static_cast<std::size_t>(ansptr_)]);
        ++ansptr_;
        if (fldptr_->mbpoff >= 0)
        {
            for (char character = *++ftmptr_; character != ' ' && character != '\0'; character = *++ftmptr_)
            {
                out(character);
            }
        }
    }

    void FsdForm::skipToAnswerEnd()
    {
        int count = 0;
        if (fldptr_->mbpoff >= 0)
        {
            int used = ansptr_;
            for (char character = *ftmptr_; character != '\0'; character = *ftmptr_, ++count)
            {
                if (character == ' ' && used++ >= anslen_)
                {
                    break;
                }
                ++ftmptr_;
            }
        }
        else
        {
            count = anslen_ - ansptr_;
        }
        ansiMove(count, 'C');
        ansptr_ = anslen_;
    }

    void FsdForm::exitField(int increment)
    {
        ansbuf_[static_cast<std::size_t>(anslen_)] = '\0';
        entfld_ = crsfld_;
        if (const int field = moveField(crsfld_ + increment, increment, -1); field != -1)
        {
            crsfld_ = field;
            if ((flags_ & ansiSession) != 0)
            {
                out(flddat_[static_cast<std::size_t>(field)].ansgto);
            }
        }
        ahdptr_ = 0;
        state_ = buffering;
        notify();
    }

    void FsdForm::hopField(int field, int increment)
    {
        const int target = moveField(field, increment, -1);
        if (target == -1)
        {
            return;
        }
        if ((flags_ & quickOutput) != 0)
        {
            // A big output is already under way: just move the cursor and shuffle when the echo drains.
            if (fldptr_->width > 40 || flddat_[static_cast<std::size_t>(target)].width > 40)
            {
                return;
            }
            fldptr_ = &flddat_[static_cast<std::size_t>(target)];
            crsfld_ = target;
            out(fldptr_->ansgto);
            flags_ |= shuffleNeeded;
        }
        else
        {
            showField(fldptr_->attr, 1);
            showCursorAt(target);
            out(fldptr_->ansgto);
            flags_ |= quickOutput;
        }
    }

    void FsdForm::beginEntry()
    {
        if ((flags_ & ansiSession) != 0)
        {
            out(fldptr_->ansgto);
            out(ibmToAnsi(crsatr_));
            if (fldptr_->mbpoff >= 0)
            {
                out(std::string_view(mbpunc_.data() + fldptr_->mbpoff));
            }
            else
            {
                spaces(fldptr_->width);
            }
            out(fldptr_->ansgto);
        }
        else
        {
            undoEntry();
        }
        ansptr_ = anslen_ = static_cast<int>(std::strlen(ansbuf_.data()));
        skipLeadingPunctuation();
    }

    void FsdForm::beginAlternateEntry()
    {
        scbAltptr_ = altptr_;
        std::strcpy(ansbuf_.data(), bufptr_);
        beginEntry();
        if ((flags_ & ansiSession) != 0)
        {
            showAnswerBuffer(-1);
            ansiMove(fldptr_->xwidth - fmtend_, 'D');
        }
        else
        {
            showAnswerBuffer(0);
        }
        flags_ &= static_cast<std::uint8_t>(~alternateStarted);
        flags_ |= quickOutput;
    }

    int FsdForm::handleAlternate(char key)
    {
        if ((fldptr_->flags & hasAlternates) == 0)
        {
            return 0;
        }
        if (key == ' ' && (fldptr_->flags & multipleChoice) != 0 && (flags_ & quickOutput) == 0)
        {
            if ((altptr_ = scbAltptr_) != nullptr)
            {
                altptr_ = nextToken(altptr_, "ALT=", false);
            }
            else if (anslen_ > 0)
            {
                altptr_ = checkForAlternate(false);
            }
            if (altptr_ == nullptr)
            {
                altptr_ = findOption("ALT=", false);
            }
            if (altptr_ == nullptr || altptr_ == scbAltptr_)
            {
                return 0;
            }
            char *end = tokenEnd(altptr_, false);
            const char saved = *end;
            *end = '\0';
            std::strcpy(bufptr_, altptr_);
            *end = saved;
            beginAlternateEntry();
            return -1;
        }
        if (key != ' ')
        {
            char *end = bufptr_;
            if ((flags_ & alternateStarted) != 0)
            {
                std::strcpy(bufptr_, ansbuf_.data());
                end += anslen_;
            }
            *end++ = key;
            *end = '\0';
            switch (checkAlternates(false))
            {
            case 0:
                break;
            case 1:
                beginAlternateEntry();
                return -1;
            default:
                if ((flags_ & alternateStarted) == 0)
                {
                    flags_ |= alternateStarted;
                    scbAltptr_ = nullptr;
                    if (anslen_ > 0)
                    {
                        ansbuf_[0] = '\0';
                        beginEntry();
                    }
                }
                return 1;
            }
        }
        return 0;
    }

    int FsdForm::handlePrintable(char key)
    {
        switch (fldptr_->fldtyp)
        {
        case 'Y':
        case '?':
            if ((fldptr_->flags & multipleChoice) != 0)
            {
                return handleAlternate(key);
            }
            return 1;
        case '#':
        case '$':
            if (((flags_ & alternateStarted) == 0 || anslen_ == 0) &&
                (isDigit(key) ||
                 (key == '-' && fldptr_->fldtyp == '$' && ansptr_ == 0 && (fldptr_->flags & noNegative) == 0)))
            {
                if ((flags_ & alternateStarted) != 0 || scbAltptr_ != nullptr)
                {
                    ansbuf_[0] = '\0';
                    beginEntry();
                    flags_ &= static_cast<std::uint8_t>(~alternateStarted);
                    scbAltptr_ = nullptr;
                }
                return 1;
            }
            return handleAlternate(key);
        default:
            return 1;
        }
    }

    void FsdForm::addPrintable(char key)
    {
        if (ansptr_ < fldptr_->width && ((fldptr_->flags & noSpaces) == 0 || key != ' '))
        {
            ansbuf_[static_cast<std::size_t>(ansptr_++)] = key;
            if (ansptr_ > anslen_)
            {
                anslen_ = ansptr_;
                ansbuf_[static_cast<std::size_t>(anslen_)] = '\0';
            }
            out((fldptr_->flags & secret) != 0 ? secretCharacter : key);
            if (fldptr_->mbpoff >= 0)
            {
                for (char character = *++ftmptr_; character != ' ' && character != '\0'; character = *++ftmptr_)
                {
                    out(character);
                }
            }
        }
    }

    int FsdForm::handleAnsiBackspace()
    {
        --ansptr_;
        if (fldptr_->mbpoff >= 0)
        {
            int count = 1;
            while (*--ftmptr_ != ' ')
            {
                ++count;
            }
            ansiMove(count, 'D');
            return 1;
        }
        out('\b');
        return 0;
    }

    bool FsdForm::bustAlternate()
    {
        if (scbAltptr_ != nullptr)
        {
            if ((fldptr_->flags & multipleChoice) != 0 || fldptr_->fldtyp != '?')
            {
                return false;
            }
            scbAltptr_ = nullptr;
        }
        return true;
    }

    void FsdForm::handleLinearBackspace()
    {
        if (ansptr_ > 0 && bustAlternate())
        {
            --ansptr_;
            --anslen_;
            if (fldptr_->mbpoff >= 0)
            {
                while (*--ftmptr_ != ' ')
                {
                    out("\b \b");
                }
            }
            out("\b \b");
            ansbuf_[static_cast<std::size_t>(anslen_)] = '\0';
        }
    }

    void FsdForm::displayRest()
    {
        const int length = anslen_;
        const int position = ansptr_;
        const bool hidden = (fldptr_->flags & secret) != 0;
        int count = 0;
        if (fldptr_->mbpoff >= 0)
        {
            int used = position;
            for (const char *punctuation = ftmptr_; used < length; ++count, ++punctuation)
            {
                if (*punctuation == ' ')
                {
                    out(hidden ? secretCharacter : ansbuf_[static_cast<std::size_t>(used)]);
                    ++used;
                }
                else
                {
                    out(*punctuation);
                }
            }
        }
        else
        {
            count = length - position;
            if (hidden)
            {
                secretCharacters(count);
            }
            else
            {
                out(std::string_view(ansbuf_.data() + position));
            }
        }
        if (hidden && length >= 1 && ansbuf_[static_cast<std::size_t>(length - 1)] == ' ')
        {
            out("\b ");
        }
        ansiMove(count, 'D');
    }

    void FsdForm::incoming(int key)
    {
        // fsdinc()
        Field *savedField = fldptr_;
        fldptr_ = &flddat_[static_cast<std::size_t>(crsfld_)];
        bufptr_ = qbuff_.data();
        bool longOutput = false;
        if (state_ == killHelp)
        {
            state_ = pointAnsi;
            gotoHelp();
            spaces(hlplen_);
            out(fldptr_->ansgto);
            longOutput = true;
        }
        switch (state_)
        {
        case pointAnsi:
            switch (key)
            {
            case keyUp:
            case keyBackTab:
            case control('U'):
                hopField(crsfld_ - 1, -1);
                break;
            case control('L'):
                // fsdqdp() asks WGSERVER for a full redisplay (FBRDSP), which its FSDBBS.C never performs.
                break;
            case '\r':
                defaultEntry();
                xitkey_ = key;
                exitField(1);
                break;
            case keyDown:
            case keyTab:
                hopField(crsfld_ + 1, 1);
                break;
            case keyControlPageUp:
            case keyControlHome:
                hopField(0, 1);
                break;
            case keyControlPageDown:
            case keyControlEnd:
                hopField(numtpl_ - 1, -1);
                break;
            case keyRight:
            case keyLeft:
            case keyHome:
            case keyEnd:
            case '\b':
                if ((flags_ & quickOutput) != 0 || (fldptr_->flags & multipleChoice) != 0)
                {
                    break;
                }
                defaultEntry();
                if (!bustAlternate())
                {
                    break;
                }
                showField(crsatr_, -1);
                out(fldptr_->ansgto);
                skipLeadingPunctuation();
                if (anslen_ > 0)
                {
                    if (key == keyRight)
                    {
                        skipCharacterAndPunctuation();
                    }
                    else if (key == keyEnd)
                    {
                        skipToAnswerEnd();
                    }
                }
                state_ = enteringAnsi;
                break;
            case control('F'):
                if ((flags_ & quickOutput) != 0 || (fldptr_->flags & multipleChoice) != 0 ||
                    fldptr_->anslen == fldptr_->width)
                {
                    break;
                }
                defaultEntry();
                if (!bustAlternate())
                {
                    break;
                }
                std::memmove(ansbuf_.data() + 1, ansbuf_.data(), static_cast<std::size_t>(++anslen_));
                ansbuf_[0] = ' ';
                out(fldptr_->ansgto);
                out(ibmToAnsi(crsatr_));
                showAnswerBuffer(-1);
                out(fldptr_->ansgto);
                skipLeadingPunctuation();
                state_ = enteringAnsi;
                break;
            case '\x7f':
            case keyDelete:
                if ((flags_ & quickOutput) != 0 || (fldptr_->flags & multipleChoice) != 0 || fldptr_->anslen == 0)
                {
                    break;
                }
                defaultEntry();
                if (!bustAlternate())
                {
                    break;
                }
                std::memmove(ansbuf_.data(), ansbuf_.data() + 1, static_cast<std::size_t>(anslen_--));
                out(fldptr_->ansgto);
                out(ibmToAnsi(crsatr_));
                showAnswerBuffer(-1);
                out(fldptr_->ansgto);
                skipLeadingPunctuation();
                state_ = enteringAnsi;
                break;
            case control('O'):
            case control('G'):
            case keyEscape:
                defaultEntry();
                xitkey_ = key;
                exitField(0);
                break;
            default:
                if (' ' <= key && key < 256 && (flags_ & quickOutput) == 0)
                {
                    defaultEntry();
                    ansptr_ = 0;
                    switch (handlePrintable(static_cast<char>(key)))
                    {
                    case 1:
                        ansbuf_[0] = '\0';
                        beginEntry();
                        addPrintable(static_cast<char>(key));
                        state_ = enteringAnsi;
                        break;
                    case -1:
                        state_ = enteringAnsi;
                        break;
                    default:
                        break;
                    }
                }
                break;
            }
            break;
        case enteringAnsi:
            switch (key)
            {
            case keyUp:
            case keyBackTab:
            case control('U'):
                xitkey_ = key;
                exitField(-1);
                break;
            case control('L'):
                break;
            case '\r':
            case keyTab:
            case keyDown:
                xitkey_ = key;
                exitField(1);
                break;
            case keyRight:
                if (ansptr_ < anslen_ && bustAlternate() && (fldptr_->flags & multipleChoice) == 0)
                {
                    ++ansptr_;
                    if (fldptr_->mbpoff >= 0)
                    {
                        int count = 1;
                        for (char character = *++ftmptr_; character != ' ' && character != '\0'; character = *++ftmptr_)
                        {
                            ++count;
                        }
                        ansiMove(count, 'C');
                    }
                    else
                    {
                        out("\x1b[C");
                    }
                }
                break;
            case keyLeft:
                if (ansptr_ > 0 && bustAlternate() && (fldptr_->flags & multipleChoice) == 0)
                {
                    --ansptr_;
                    if (fldptr_->mbpoff >= 0)
                    {
                        int count = 1;
                        while (*--ftmptr_ != ' ')
                        {
                            ++count;
                        }
                        ansiMove(count, 'D');
                    }
                    else
                    {
                        out("\x1b[D");
                    }
                }
                break;
            case keyHome:
                if ((fldptr_->flags & multipleChoice) == 0 && bustAlternate())
                {
                    ansptr_ = 0;
                    if (fldptr_->mbpoff >= 0)
                    {
                        ftmptr_ = mbpunc_.data() + fldptr_->mbpoff;
                    }
                    out(fldptr_->ansgto);
                }
                break;
            case keyEnd:
                if ((fldptr_->flags & multipleChoice) == 0 && bustAlternate())
                {
                    skipToAnswerEnd();
                }
                break;
            case control('F'):
            {
                if (anslen_ >= fldptr_->width || !bustAlternate())
                {
                    break;
                }
                const int length = ++anslen_;
                const int position = ansptr_;
                std::memmove(ansbuf_.data() + position + 1, ansbuf_.data() + position,
                             static_cast<std::size_t>(length - position));
                ansbuf_[static_cast<std::size_t>(position)] = ' ';
                displayRest();
                break;
            }
            case '\x7f':
            case keyDelete:
            {
                const int position = ansptr_;
                const int length = anslen_;
                if (position == length || !bustAlternate())
                {
                    break;
                }
                if (position == length - 1)
                {
                    out(" \b");
                }
                else
                {
                    std::memmove(ansbuf_.data() + position, ansbuf_.data() + position + 1,
                                 static_cast<std::size_t>(length - position - 1));
                    ansbuf_[static_cast<std::size_t>(length - 1)] = ' ';
                    displayRest();
                }
                ansbuf_[static_cast<std::size_t>(--anslen_)] = '\0';
                break;
            }
            case '\b':
            {
                const int position = ansptr_;
                if (position == 0 || !bustAlternate())
                {
                    break;
                }
                const int length = anslen_;
                if (length == position)
                {
                    handleAnsiBackspace();
                    out(" \b");
                }
                else
                {
                    std::memmove(ansbuf_.data() + position - 1, ansbuf_.data() + position,
                                 static_cast<std::size_t>(length - position));
                    ansbuf_[static_cast<std::size_t>(length - 1)] = ' ';
                    handleAnsiBackspace();
                    displayRest();
                }
                ansbuf_[static_cast<std::size_t>(--anslen_)] = '\0';
                break;
            }
            case control('O'):
            case control('G'):
            case keyEscape:
                xitkey_ = key;
                exitField(0);
                break;
            default:
                if (' ' <= key && key < 256 && handlePrintable(static_cast<char>(key)) == 1)
                {
                    addPrintable(static_cast<char>(key));
                }
                break;
            }
            break;
        case pointLinear:
            if ('!' <= key && key < 256)
            {
                state_ = enteringLinear;
                ansptr_ = 0;
                if (handlePrintable(static_cast<char>(key)) == 1)
                {
                    ansbuf_[0] = '\0';
                    beginEntry();
                    addPrintable(static_cast<char>(key));
                }
                ansptr_ = anslen_;
                break;
            }
            [[fallthrough]];
        case enteringLinear:
            switch (key)
            {
            case keyDown:
            case '\r':
            case keyTab:
                xitkey_ = key;
                if (crsfld_ < numtpl_ - 1)
                {
                    exitField(1);
                }
                else
                {
                    exitField(0);
                    ++crsfld_;
                }
                break;
            case keyUp:
            case keyBackTab:
            case control('U'):
                if (moveField(crsfld_ - 1, -1, -1) == -1)
                {
                    break;
                }
                if (state_ == enteringLinear)
                {
                    undoEntry();
                }
                xitkey_ = key;
                exitField(-1);
                flags_ |= ignoreAnswer;
                break;
            case control('L'):
                break;
            case '\b':
            case '\x7f':
            case keyDelete:
                state_ = enteringLinear;
                handleLinearBackspace();
                break;
            case control('O'):
            case control('G'):
            case keyEscape:
                xitkey_ = key;
                exitField(0);
                break;
            default:
                if (' ' <= key && key < 256)
                {
                    state_ = enteringLinear;
                    if (handlePrintable(static_cast<char>(key)) == 1)
                    {
                        addPrintable(static_cast<char>(key));
                    }
                }
                break;
            }
            break;
        case buffering:
        case catchingUp:
            if (ahdptr_ <= static_cast<int>(typahd_.size()) - 2)
            {
                if ((key & 0xff00) != 0)
                {
                    typahd_[static_cast<std::size_t>(ahdptr_++)] = '\0';
                    key >>= 8;
                }
                typahd_[static_cast<std::size_t>(ahdptr_++)] = static_cast<char>(key);
            }
            break;
        default:
            break;
        }
        if (longOutput)
        {
            flags_ |= quickOutput;
        }
        bufptr_ = pbuff_.data();
        fldptr_ = savedField;
    }

    void FsdForm::outputEmpty()
    {
        // fsdqoe()
        flags_ &= static_cast<std::uint8_t>(~quickOutput);
        if ((flags_ & shuffleNeeded) == 0)
        {
            return;
        }
        flags_ &= static_cast<std::uint8_t>(~shuffleNeeded);
        Field *savedField = fldptr_;
        bufptr_ = qbuff_.data();
        if (state_ == pointAnsi || state_ == killHelp)
        {
            fldptr_ = &flddat_[static_cast<std::size_t>(shffld_)];
            showField(fldptr_->attr, 1);
            showCursorAt(crsfld_);
            out(fldptr_->ansgto);
        }
        bufptr_ = pbuff_.data();
        fldptr_ = savedField;
    }

    int FsdForm::translateKey(char key)
    {
        // ainchr(): ANSI X3.64 keystroke sequences to Worldgroup keystroke codes. A sign-extended byte, as the
        // original's CHAR parameter gives, is masked by the caller.
        enum
        {
            waitEscape = 0,
            waitBracket = 1,
            waitCode = 2,
            waitFunction = 3,
        };

        int result = 0;
        switch (keyState_)
        {
        default:
            keyState_ = waitEscape;
            [[fallthrough]];
        case waitEscape:
            if (key != keyEscape)
            {
                return key;
            }
            keyState_ = waitBracket;
            return 0;
        case waitBracket:
            switch (key)
            {
            case '[':
                keyState_ = waitCode;
                return 0;
            case 'O':
                keyState_ = waitFunction;
                result = 0;
                break;
            default:
                keyState_ = waitEscape;
                result = key;
                break;
            }
            break;
        case waitCode:
            switch (key)
            {
            case 'A':
                keyState_ = waitEscape;
                return keyUp;
            case 'B':
                keyState_ = waitEscape;
                return keyDown;
            case 'C':
                keyState_ = waitEscape;
                return keyRight;
            case 'D':
                keyState_ = waitEscape;
                return keyLeft;
            case 'H':
            case 'f':
                result = keyHome;
                break;
            case 'K':
                result = keyEnd;
                break;
            default:
                if (isDigit(key) || key == ';')
                {
                    return 0;
                }
                result = 0;
                break;
            }
            keyState_ = waitEscape;
            break;
        case waitFunction:
            switch (key)
            {
            case 'P':
                result = keyF1;
                break;
            case 'Q':
                result = keyF2;
                break;
            case 'W':
                result = keyF3;
                break;
            case 'x':
                result = keyF4;
                break;
            case 't':
                result = keyF5;
                break;
            case 'u':
                result = keyF6;
                break;
            case 'q':
                result = keyF7;
                break;
            case 'r':
                result = keyF8;
                break;
            default:
                result = 0;
                break;
            }
            keyState_ = waitEscape;
            break;
        }
        return result;
    }

    // ---- Session entry points (FSDBBS.C)
    // ------------------------------------------------------------------------------

    void FsdForm::prepare(std::string_view messageText, std::string_view fieldSpecification, bool fullScreen)
    {
        templateText_.assign(messageText);
        fullScreen_ = fullScreen;
        fldspc_.assign(fieldSpecification.begin(), fieldSpecification.end());
        fldspc_.push_back('\0');
        // fsdroom(): getmsg() for display only, the getasc() form for both entry modes.
        auto templateText = refreshTemplate();
        ppctmp_ = templateText.data();
        if (preprocess(fullScreen) > 0)
        {
            throw std::runtime_error(std::string("FSD template or field specification error: ") + fsdemg_.data());
        }
        ppctmp_ = nullptr;
    }

    void FsdForm::setAnswers(std::string_view answers)
    {
        // fsdapr(): answers are "NAME=value\0" strings; keep a double-NUL end for fsdxan().
        std::string terminated(answers);
        terminated.push_back('\0');
        terminated.push_back('\0');
        installAnswers(terminated.data());
        crsatr_ = 0x70;
    }

    void FsdForm::drawBackground()
    {
        // fsdbkg(fsdrft())
        out("\x1b[0m\x1b[2J\x1b[0m");
        auto templateText = refreshTemplate();
        display(templateText.data());
    }

    void FsdForm::begin(Verifier verifier)
    {
        // fsdego()
        fldvfy_ = std::move(verifier);
        if (fullScreen_)
        {
            enter(0);
        }
        else
        {
            enterLinear();
        }
        keyState_ = 0; // ainbeg()
        active_ = true;
        finishing_ = false;
    }

    void FsdForm::receive(std::string_view bytes)
    {
        for (const char byte : bytes)
        {
            if (!active_ || finishing_)
            {
                break;
            }
            // fsdchi(): returns at once when the session has no answer buffer.
            int key = translateKey(byte);
            if (key != 0)
            {
                if (key < 256)
                {
                    key &= europeanMask;
                }
                incoming(key);
            }
        }
        if (active_ && !finishing_)
        {
            outputEmpty();
        }
    }

    int FsdForm::cycle()
    {
        // fsdsts() for each CYCLE the session asked for with fsdnfy().
        while (active_ && notified_)
        {
            notified_ = false;
            if (!finishing_)
            {
                switch (process())
                {
                case 1:
                    saved_ = true;
                    finishing_ = true;
                    notify();
                    break;
                case -1:
                    saved_ = false;
                    finishing_ = true;
                    notify();
                    break;
                default:
                    break;
                }
            }
            else
            {
                // goback(): the output buffer is always empty here, so return at once.
                if (fullScreen_)
                {
                    char move[16];
                    std::snprintf(move, sizeof(move), "\x1b[%d;1f", std::min(screenLines, maxy_ + 1));
                    out(move);
                }
                out("\x1b[0;1;32m");
                active_ = false;
                return saved_ ? 1 : -1;
            }
        }
        return 0;
    }

    // ---- Answer access
    // ------------------------------------------------------------------------------------------------

    std::uint8_t &FsdForm::fieldFlags(int field)
    {
        return flddat_.at(static_cast<std::size_t>(field)).flags;
    }

    const char *FsdForm::answer(int field) const
    {
        return newans_.data() + flddat_.at(static_cast<std::size_t>(field)).ansoff;
    }

    const char *FsdForm::answerNamed(const char *name)
    {
        const auto length = std::strlen(name);
        char *scan = newans_.data();
        for (; *scan != '\0'; scan += std::strlen(scan) + 1)
        {
            if (sameTo(name, scan) && scan[length] == '=')
            {
                return scan + length + 1;
            }
        }
        return scan;
    }

    int FsdForm::ordinal(int field)
    {
        fldptr_ = &flddat_.at(static_cast<std::size_t>(field));
        std::strcpy(bufptr_, newans_.data() + fldptr_->ansoff);
        if (checkAlternates(false) == 1)
        {
            stuffAnswer();
            return altcnt_;
        }
        return -1;
    }

    void FsdForm::setError(std::string_view text)
    {
        const auto length = std::min(text.size(), fsdemg_.size() - 1);
        std::memcpy(fsdemg_.data(), text.data(), length);
        fsdemg_[length] = '\0';
    }

    int FsdForm::verifyAskDoneAtEnd(int field, char *answer)
    {
        // vfyadn()
        if (field == numtpl_ - 1)
        {
            switch (xitkey_)
            {
            case keyTab:
            case keyDown:
                if ((flags_ & ansiSession) == 0 || !upDownWrap)
                {
                    break;
                }
                [[fallthrough]];
            case keyUp:
            case keyBackTab:
            case control('U'):
            case control('G'):
            case control('O'):
            case keyEscape:
                return verifyDefault;
            default:
                break;
            }
            switch (upper(answer[0]))
            {
            case 'S':
            case 'Y':
            case 'D':
                exitSession(save);
                return verifyOk;
            case 'Q':
            case 'X':
            case 'A':
                exitSession(quit);
                return verifyOk;
            case 'E':
            case 'N':
                crsfld_ = 0;
                return verifyDefault;
            default:
                break;
            }
        }
        else if ((xitkey_ == control('O') || xitkey_ == keyEscape) &&
                 (chgcnt_ > 0 || std::strcmp(answer, newans_.data() + fldptr_->ansoff) != 0))
        {
            setError("Are you sure?  Enter QUIT or ^O to quit now.");
            crsfld_ = numtpl_ - 1;
            xitkey_ = 0;
        }
        return verifyCheck;
    }

} // namespace wccmmud::runtime
