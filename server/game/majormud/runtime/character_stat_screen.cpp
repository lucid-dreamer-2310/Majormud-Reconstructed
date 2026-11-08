#include "character_stat_screen.hpp"

#include <algorithm>
#include <array>

namespace wccmmud::runtime
{
namespace
{

constexpr std::size_t kWidth = 79; // Avoid the terminal's column-80 wrap.
constexpr std::size_t kHeight = 21;
constexpr char kHorizontal = '\xc4'; // CP437 box-drawing characters.
constexpr char kVertical = '\xb3';
constexpr char kTopLeft = '\xda';
constexpr char kTopRight = '\xbf';
constexpr char kBottomLeft = '\xc0';
constexpr char kBottomRight = '\xd9';

enum class Color : std::uint8_t
{
    normal,
    frame,
    darkFrame,
    cyan,
    brightCyan,
    brightWhite,
    red,
    magenta,
    brightMagenta,
    selected,
};

std::string_view escape(Color color)
{
    switch (color)
    {
    case Color::normal:
        return "\x1b[0;37m";
    case Color::frame:
        return "\x1b[0;37m";
    case Color::darkFrame:
        return "\x1b[1;30m";
    case Color::cyan:
        return "\x1b[0;36m";
    case Color::brightCyan:
        return "\x1b[1;36m";
    case Color::brightWhite:
        return "\x1b[1;37m";
    case Color::red:
        return "\x1b[0;31m";
    case Color::magenta:
        return "\x1b[0;35m";
    case Color::brightMagenta:
        return "\x1b[1;35m";
    case Color::selected:
        return "\x1b[0;30;47m";
    }
    return "\x1b[0m";
}

struct Cell
{
        char glyph = ' ';
        Color color = Color::normal;
};

class Canvas
{
    public:
        void put(std::size_t row, std::size_t column, char glyph, Color color = Color::frame)
        {
            if (row < kHeight && column < kWidth)
            {
                cells_[row][column] = {glyph, color};
            }
        }

        void write(std::size_t row, std::size_t column, std::string_view text, Color color, std::size_t limit = kWidth)
        {
            if (row >= kHeight || column >= kWidth)
            {
                return;
            }
            const auto count = std::min({text.size(), limit, kWidth - column});
            for (std::size_t index = 0; index < count; ++index)
            {
                put(row, column + index, text[index], color);
            }
        }

        void value(std::size_t row, std::size_t column, std::string_view text, std::size_t width, bool selected)
        {
            std::string field(text.substr(0, width));
            if (selected)
            {
                field.resize(width, ' ');
            }
            write(row, column, field, selected ? Color::selected : Color::brightWhite);
        }

        void horizontal(std::size_t row, std::size_t first, std::size_t last, Color color = Color::frame)
        {
            for (auto column = first; column <= last; ++column)
            {
                put(row, column, kHorizontal, color);
            }
        }

        void vertical(std::size_t column, std::size_t first, std::size_t last, Color color = Color::frame)
        {
            for (auto row = first; row <= last; ++row)
            {
                put(row, column, kVertical, color);
            }
        }

        std::string render() const
        {
            std::string output = "\x1b[2J\x1b[H";
            for (const auto &row : cells_)
            {
                std::size_t used = row.size();
                while (used > 0 && row[used - 1].glyph == ' ')
                {
                    --used;
                }
                Color active = Color::normal;
                output += escape(active);
                for (std::size_t column = 0; column < used; ++column)
                {
                    if (row[column].color != active)
                    {
                        active = row[column].color;
                        output += escape(active);
                    }
                    output.push_back(row[column].glyph);
                }
                output += "\x1b[0m\r\n";
            }
            return output;
        }

    private:
        std::array<std::array<Cell, kWidth>, kHeight> cells_{};
};

std::string leftPadded(std::int32_t value, std::size_t width)
{
    auto text = std::to_string(value);
    if (text.size() < width)
    {
        text.insert(0, width - text.size(), ' ');
    }
    return text;
}

void drawBorder(Canvas &canvas)
{
    canvas.put(0, 4, '.');
    canvas.horizontal(0, 5, 42);
    canvas.put(0, 43, '.');
    canvas.horizontal(0, 44, 46);
    canvas.put(0, 47, '.');
    canvas.put(1, 3, '/');
    canvas.put(1, 45, '/');
    canvas.put(1, 48, '\\');
    canvas.vertical(3, 2, 19);
    canvas.vertical(43, 2, 19);
    canvas.put(20, 2, '\\');
    canvas.horizontal(20, 3, 39);
    canvas.put(20, 40, '\\');
    canvas.put(20, 43, '/');

    canvas.put(1, 52, kTopLeft, Color::darkFrame);
    canvas.horizontal(1, 53, 77, Color::darkFrame);
    canvas.put(1, 78, kTopRight, Color::darkFrame);
    canvas.vertical(52, 2, 12, Color::darkFrame);
    canvas.vertical(78, 2, 12, Color::darkFrame);
    canvas.put(13, 52, kBottomLeft, Color::darkFrame);
    canvas.horizontal(13, 53, 77, Color::darkFrame);
    canvas.put(13, 78, kBottomRight, Color::darkFrame);

    canvas.horizontal(9, 44, 51, Color::darkFrame);
    canvas.horizontal(16, 44, 51, Color::darkFrame);
    canvas.horizontal(19, 44, 51, Color::darkFrame);
}

void drawLabel(Canvas &canvas, std::size_t row, std::string_view label)
{
    canvas.write(row, 5, "\xaf", Color::red); // »
    canvas.write(row, 7, label, Color::cyan);
    canvas.write(row, 42, "\xae", Color::red); // «
}

} // namespace

std::string renderCharacterStatScreen(const CharacterStatScreenView &view)
{
    Canvas canvas;
    drawBorder(canvas);
    canvas.write(1, 6, "M A J O R  M U D Character Creation", Color::brightCyan);
    canvas.write(1, 56, "Point Cost Chart", Color::brightMagenta);

    drawLabel(canvas, 3, "Given Name");
    drawLabel(canvas, 4, "Family Name");
    drawLabel(canvas, 5, "Race");
    drawLabel(canvas, 6, "Class");
    canvas.value(3, 22, view.givenName, 18, view.selectedField == 0);
    canvas.value(4, 22, view.familyName, 18, view.selectedField == 1);
    canvas.value(5, 22, view.raceName, 18, false);
    canvas.value(6, 22, view.className, 18, false);

    constexpr std::array<std::size_t, 6> order{{2, 0, 1, 4, 3, 5}};
    constexpr std::array<std::string_view, 6> labels{{
        "Strength",
        "Intellect",
        "Willpower",
        "Agility",
        "Health",
        "Charm",
    }};
    for (std::size_t editor = 0; editor < order.size(); ++editor)
    {
        const auto row = 8 + editor;
        const auto index = order[editor];
        drawLabel(canvas, row, labels[editor]);
        const auto range =
            "(" + leftPadded(view.minimumStats[index], 3) + " to " + leftPadded(view.maximumStats[index], 3) + ")";
        canvas.write(row, 19, range, Color::normal);
        canvas.value(row, 37, leftPadded(view.currentStats[index], 3), 3,
                     view.selectedField == static_cast<int>(editor) + 4);
    }

    canvas.write(15, 5, "\xaf", Color::red);
    canvas.write(16, 5, "\xaf", Color::red);
    canvas.write(17, 5, "\xaf", Color::red);
    canvas.write(15, 8, "Hair Length", Color::cyan);
    canvas.write(16, 8, "Hair Colour", Color::cyan);
    canvas.write(17, 8, "Eye Colour", Color::cyan);
    canvas.value(15, 23, view.hairLength, 16, view.selectedField == 10);
    canvas.value(16, 23, view.hairColor, 16, view.selectedField == 11);
    canvas.value(17, 23, view.eyeColor, 16, view.selectedField == 12);
    for (const auto row : {15, 16, 17})
    {
        canvas.write(row, 42, "\xae", Color::red);
    }

    canvas.write(19, 5, "\xaf", Color::red);
    canvas.write(19, 8, "Exit:", Color::cyan);
    canvas.value(19, 15, view.exitChoice, 4, view.selectedField == 13);
    canvas.write(19, 21, "\xae", Color::red);
    canvas.write(19, 24, "\xaf", Color::red);
    canvas.write(19, 27, "CP Left:", Color::cyan);
    canvas.write(19, 36, leftPadded(view.characterPointsRemaining, 4), Color::brightWhite);
    canvas.write(19, 42, "\xae", Color::red);

    canvas.write(3, 53, "1st 10 points: 1 CP each", Color::magenta);
    canvas.write(4, 53, "2nd 10 points: 2 CP each", Color::magenta);
    canvas.write(5, 53, "3rd 10 points: 3 CP each", Color::magenta);
    canvas.write(6, 57, "... and so on ...", Color::frame);
    canvas.write(8, 53, "+10 to base stat:  10 CP", Color::magenta);
    canvas.write(9, 53, "+20 to base stat:  30 CP", Color::magenta);
    canvas.write(10, 53, "+30 to base stat:  60 CP", Color::magenta);
    canvas.write(11, 53, "+40 to base stat: 100 CP", Color::magenta);
    canvas.write(12, 53, "+50 to base stat: 150 CP", Color::magenta);
    canvas.write(13, 57, "... and so on ...", Color::frame);

    canvas.write(15, 54, "Type at Stat: then Enter", Color::brightCyan);
    canvas.write(16, 54, "Tab or arrows move fields", Color::brightCyan);
    canvas.write(17, 54, "Space cycles appearance", Color::brightCyan);
    canvas.write(19, 52, "SAVE your character or EXIT", Color::brightWhite);
    return canvas.render();
}

} // namespace wccmmud::runtime
