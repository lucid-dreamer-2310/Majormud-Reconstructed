using System.Text;

namespace Wayfarer.Terminal;

public readonly record struct Cell(string Text, int Foreground = -1, int Background = -1,
    bool Bold = false, bool Inverse = false, bool Underline = false, bool Italic = false, bool Hidden = false);
public sealed record JournalLine(long Sequence, string Text);
public sealed record ScreenSnapshot(int Columns, int Rows, long Revision, long Sequence, long ScrollCount,
    int CursorX, int CursorY, bool CursorHidden, Cell[][] Cells, string[] Text, string[] Unsupported);

/// <summary>Incremental VT100/ANSI state machine. Feed on one owner thread (or under a lock).
/// No networking, WPF, clocks, or dependency on a desktop runtime.</summary>
public sealed class TerminalScreen
{
    private enum State { Ground, Escape, Csi, Osc, OscEscape, Charset, Hash, String, StringEscape }
    private State state;
    private readonly Decoder decoder;
    private readonly StringBuilder parameters = new();
    private readonly Queue<JournalLine> journal = new();
    private readonly HashSet<string> unsupported = [];
    private readonly HashSet<int> tabs = [];
    private Cell[][] cells;
    private Cell style = new(" ");
    private int x, y, top, bottom, savedX, savedY;
    private Cell savedStyle = new(" ");
    private bool wrap = true, pendingWrap, origin, insert, newline, hidden;
    private bool g0Graphics, g1Graphics, useG1, designateG1;
    private readonly int backlogLimit;
    public int Columns { get; }
    public int Rows { get; }
    public long Revision { get; private set; }
    public long Sequence { get; private set; }
    public long ScrollCount { get; private set; }
    public event Action<byte[]>? Reply;

    public static Encoding GetEncoding(string name)
    {
        Encoding.RegisterProvider(CodePagesEncodingProvider.Instance);
        return Encoding.GetEncoding(name.Equals("cp437", StringComparison.OrdinalIgnoreCase) ? "ibm437" : name,
            EncoderFallback.ExceptionFallback, DecoderFallback.ReplacementFallback);
    }

    public TerminalScreen(string encoding = "cp437", int columns = 80, int rows = 25, int backlog = 50000)
    {
        if (columns is < 1 or > 512 || rows is < 1 or > 256 || backlog < 1) throw new ArgumentOutOfRangeException(nameof(columns));
        Columns = columns; Rows = rows; backlogLimit = backlog;
        decoder = GetEncoding(encoding).GetDecoder();
        cells = NewGrid(); Reset();
    }
    private Cell[] BlankRow() => Enumerable.Repeat(style with { Text = " " }, Columns).ToArray();
    private Cell[][] NewGrid() => Enumerable.Range(0, Rows).Select(_ => BlankRow()).ToArray();
    private void Reset()
    {
        x = y = top = savedX = savedY = 0; bottom = Rows - 1;
        wrap = true; pendingWrap = origin = insert = newline = hidden = false;
        g0Graphics = g1Graphics = useG1 = false; style = savedStyle = new(" ");
        cells = NewGrid(); tabs.Clear();
        for (int i = 8; i < Columns; i += 8) tabs.Add(i);
        state = State.Ground; parameters.Clear();
    }
    public void Feed(ReadOnlySpan<byte> bytes)
    {
        char[] chars = new char[decoder.GetCharCount(bytes, false)];
        int count = decoder.GetChars(bytes, chars, false);
        for (int i = 0; i < count; i++) Consume(chars[i]);
        Revision++;
    }
    private void Consume(char c)
    {
        if (c is '\x18' or '\x1a') { state = State.Ground; parameters.Clear(); return; }
        if (state is State.Osc or State.OscEscape or State.String or State.StringEscape)
        {
            bool osc = state is State.Osc or State.OscEscape;
            if ((osc && c == '\a') || ((state is State.OscEscape or State.StringEscape) && c == '\\')) state = State.Ground;
            else if (c == '\x1b') state = osc ? State.OscEscape : State.StringEscape;
            else state = osc ? State.Osc : State.String;
            return;
        }
        if (c == '\x1b') { state = State.Escape; parameters.Clear(); return; }
        if (c < ' ' || c == '\x7f')
        {
            switch (c)
            {
                case '\b': x = Math.Max(0, x - 1); pendingWrap = false; break;
                case '\t': x = tabs.Where(t => t > x).DefaultIfEmpty(Columns - 1).Min(); pendingWrap = false; break;
                case '\r': x = 0; pendingWrap = false; break;
                case '\n': case '\v': case '\f': Index(); if (newline) x = 0; break;
                case '\x0e': useG1 = true; break;
                case '\x0f': useG1 = false; break;
            }
            return;
        }
        switch (state)
        {
            case State.Ground: Put(c); break;
            case State.Charset:
                if (designateG1) g1Graphics = c == '0'; else g0Graphics = c == '0';
                state = State.Ground; break;
            case State.Hash:
                if (c == '8') cells = Enumerable.Range(0, Rows).Select(_ => Enumerable.Repeat(new Cell("E"), Columns).ToArray()).ToArray();
                state = State.Ground; break;
            case State.Escape:
                state = State.Ground;
                switch (c)
                {
                    case '[': state = State.Csi; parameters.Clear(); break;
                    case ']': state = State.Osc; break;
                    case 'P': case '^': case '_': state = State.String; break;
                    case '(': case ')': designateG1 = c == ')'; state = State.Charset; break;
                    case '#': state = State.Hash; break;
                    case '7': SaveCursor(); break;
                    case '8': RestoreCursor(); break;
                    case 'D': Index(); break;
                    case 'E': Index(); x = 0; break;
                    case 'M': if (y == top) ScrollDown(1); else y = Math.Max(0, y - 1); pendingWrap = false; break;
                    case 'H': tabs.Add(x); break;
                    case 'c': Reset(); break;
                    case 'Z': Respond("\x1b[?1;2c"); break;
                    case '=': case '>': break; // keypad mode does not change the screen
                    default: Unknown("ESC " + c); break;
                }
                break;
            case State.Csi:
                if (c is >= '@' and <= '~') { Csi(c, parameters.ToString()); state = State.Ground; }
                else if (parameters.Length < 256) parameters.Append(c);
                else { Unknown("oversized CSI"); state = State.Ground; }
                break;
        }
    }
    private void Put(char c)
    {
        if (pendingWrap && wrap) { x = 0; Index(); }
        pendingWrap = false;
        string glyph = c.ToString();
        if ((useG1 ? g1Graphics : g0Graphics) && c is >= '`' and <= '~')
            glyph = "◆▒␉␌␍␊°±␤␋┘┐┌└┼⎺⎻─⎼⎽├┤┴┬│≤≥π≠£·"[c - '`'].ToString();
        if (insert) { for (int col = Columns - 1; col > x; col--) cells[y][col] = cells[y][col - 1]; }
        cells[y][x] = style with { Text = glyph };
        if (x == Columns - 1) pendingWrap = true; else x++;
    }
    private void Publish()
    {
        journal.Enqueue(new(++Sequence, RowText(y).TrimEnd()));
        while (journal.Count > backlogLimit) journal.Dequeue();
    }
    private void Index()
    {
        Publish(); pendingWrap = false;
        if (y == bottom) ScrollUp(1); else y = Math.Min(Rows - 1, y + 1);
    }
    private void ScrollUp(int count)
    {
        count = Math.Clamp(count, 1, bottom - top + 1);
        for (int row = top; row <= bottom - count; row++) cells[row] = cells[row + count];
        for (int row = bottom - count + 1; row <= bottom; row++) cells[row] = BlankRow();
        if (top == 0 && bottom == Rows - 1) ScrollCount += count;
    }
    private void ScrollDown(int count)
    {
        count = Math.Clamp(count, 1, bottom - top + 1);
        for (int row = bottom; row >= top + count; row--) cells[row] = cells[row - count];
        for (int row = top; row < top + count; row++) cells[row] = BlankRow();
    }
    private void SaveCursor() { savedX = x; savedY = y; savedStyle = style; }
    private void RestoreCursor() { x = savedX; y = savedY; style = savedStyle; pendingWrap = false; }
    private void Respond(string text) => Reply?.Invoke(Encoding.ASCII.GetBytes(text));
    private void Unknown(string text) { if (unsupported.Count < 100) unsupported.Add(text); }
    private void Erase(int row, int start, int end)
    {
        for (int col = Math.Max(0, start); col <= Math.Min(Columns - 1, end); col++) cells[row][col] = style with { Text = " " };
    }
    private void Csi(char command, string raw)
    {
        bool dec = raw.StartsWith('?');
        string body = raw.TrimStart('?', '>', '!');
        int[] p = body.Split(';').Select(v => int.TryParse(v, out int n) ? Math.Clamp(n, 0, 1000000) : 0).ToArray();
        int P(int i, int fallback = 1) => i < p.Length && p[i] != 0 ? p[i] : fallback;
        int count = Math.Min(10000, P(0));
        if (command != 'm') pendingWrap = false;
        switch (command)
        {
            case 'A': y = Math.Max(origin ? top : 0, y - count); break;
            case 'B': case 'e': y = Math.Min(origin ? bottom : Rows - 1, y + count); break;
            case 'C': case 'a': x = Math.Min(Columns - 1, x + count); break;
            case 'D': x = Math.Max(0, x - count); break;
            case 'E': y = Math.Min(Rows - 1, y + count); x = 0; break;
            case 'F': y = Math.Max(0, y - count); x = 0; break;
            case 'G': case '`': x = Math.Clamp(count - 1, 0, Columns - 1); break;
            case 'd': y = Math.Clamp(count - 1 + (origin ? top : 0), origin ? top : 0, origin ? bottom : Rows - 1); break;
            case 'H': case 'f':
                y = Math.Clamp(P(0) - 1 + (origin ? top : 0), origin ? top : 0, origin ? bottom : Rows - 1);
                x = Math.Clamp(P(1) - 1, 0, Columns - 1); break;
            case 'J':
                if (p[0] == 0) { Erase(y, x, Columns - 1); for (int r = y + 1; r < Rows; r++) Erase(r, 0, Columns - 1); }
                else if (p[0] == 1) { Erase(y, 0, x); for (int r = 0; r < y; r++) Erase(r, 0, Columns - 1); }
                else if (p[0] == 2) cells = NewGrid();
                else if (p[0] == 3) journal.Clear();
                break;
            case 'K': Erase(y, p[0] == 0 ? x : 0, p[0] == 1 ? x : Columns - 1); break;
            case 'X': Erase(y, x, x + count - 1); break;
            case '@':
                count = Math.Min(count, Columns - x);
                for (int c = Columns - 1; c >= x + count; c--) cells[y][c] = cells[y][c - count];
                Erase(y, x, x + count - 1); break;
            case 'P':
                count = Math.Min(count, Columns - x);
                for (int c = x; c < Columns - count; c++) cells[y][c] = cells[y][c + count];
                Erase(y, Columns - count, Columns - 1); break;
            case 'L': case 'M':
                if (y >= top && y <= bottom)
                {
                    int oldTop = top; top = y;
                    if (command == 'L') ScrollDown(count); else ScrollUp(count);
                    top = oldTop;
                }
                break;
            case 'S': ScrollUp(count); break;
            case 'T': ScrollDown(count); break;
            case 'r':
                int a = P(0) - 1, b = P(1, Rows) - 1;
                if (a >= 0 && b < Rows && a < b) { top = a; bottom = b; x = 0; y = origin ? top : 0; }
                break;
            case 's': SaveCursor(); break;
            case 'u': RestoreCursor(); break;
            case 'g': if (p[0] == 3) tabs.Clear(); else if (p[0] == 0) tabs.Remove(x); break;
            case 'h': case 'l':
                foreach (int mode in p)
                {
                    bool set = command == 'h';
                    if (dec && mode == 7) wrap = set;
                    else if (dec && mode == 6) { origin = set; x = 0; y = origin ? top : 0; }
                    else if (dec && mode == 25) hidden = !set;
                    else if (!dec && mode == 4) insert = set;
                    else if (!dec && mode == 20) newline = set;
                    else if (dec && mode == 1) { } // keyboard is sent with standard arrow sequences
                    else Unknown($"CSI {(dec ? "?" : "")}{mode}{command}");
                }
                break;
            case 'm': Sgr(p); break;
            case 'n': if (p[0] == 5) Respond("\x1b[0n"); else if (p[0] == 6) Respond($"\x1b[{y + 1};{x + 1}R"); break;
            case 'c': Respond("\x1b[?1;2c"); break;
            default: Unknown("CSI " + raw + command); break;
        }
    }
    private void Sgr(int[] values)
    {
        for (int i = 0; i < values.Length; i++)
        {
            int v = values[i];
            switch (v)
            {
                case 0: style = new(" "); break;
                case 1: style = style with { Bold = true }; break;
                case 3: style = style with { Italic = true }; break;
                case 4: style = style with { Underline = true }; break;
                case 7: style = style with { Inverse = true }; break;
                case 8: style = style with { Hidden = true }; break;
                case 22: style = style with { Bold = false }; break;
                case 23: style = style with { Italic = false }; break;
                case 24: style = style with { Underline = false }; break;
                case 27: style = style with { Inverse = false }; break;
                case 28: style = style with { Hidden = false }; break;
                case 39: style = style with { Foreground = -1 }; break;
                case 49: style = style with { Background = -1 }; break;
                case >= 30 and <= 37: style = style with { Foreground = v - 30 }; break;
                case >= 40 and <= 47: style = style with { Background = v - 40 }; break;
                case >= 90 and <= 97: style = style with { Foreground = v - 90 + 8 }; break;
                case >= 100 and <= 107: style = style with { Background = v - 100 + 8 }; break;
                case 38: case 48:
                    int color;
                    if (i + 2 < values.Length && values[i + 1] == 5) { color = Math.Clamp(values[i + 2], 0, 255); i += 2; }
                    else if (i + 4 < values.Length && values[i + 1] == 2)
                    { color = 0x1000000 | (Math.Clamp(values[i + 2], 0, 255) << 16) | (Math.Clamp(values[i + 3], 0, 255) << 8) | Math.Clamp(values[i + 4], 0, 255); i += 4; }
                    else break;
                    style = v == 38 ? style with { Foreground = color } : style with { Background = color }; break;
            }
        }
    }
    private string RowText(int row) => string.Concat(cells[row].Select(c => c.Text));
    public string CurrentLine => RowText(y).TrimEnd();
    public JournalLine[] LinesAfter(long sequence = 0) => journal.Where(l => l.Sequence > sequence).ToArray();
    public string TextSince(long sequence = 0) => string.Join('\n', LinesAfter(sequence).Select(l => l.Text).Append(CurrentLine));
    public ScreenSnapshot Snapshot() => new(Columns, Rows, Revision, Sequence, ScrollCount, x, y, hidden,
        cells.Select(r => r.ToArray()).ToArray(), Enumerable.Range(0, Rows).Select(RowText).ToArray(), unsupported.Order().ToArray());
}
