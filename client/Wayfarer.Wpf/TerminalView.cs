using System.Globalization;
using System.IO;
using System.Windows;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Media.Imaging;
using Wayfarer.Core;
using Wayfarer.Terminal;

namespace Wayfarer.Wpf;

/// <summary>A single retained drawing surface. ANSI output is never laid out as flowing text.</summary>
public sealed class TerminalView : FrameworkElement
{
    private DrawingGroup? frame, previous;
    private ScreenSnapshot? screen;
    private readonly Dictionary<(string, int, bool, bool, bool), FormattedText> glyphs = [];
    private readonly Dictionary<int, Brush> brushes = [];
    private string[] palette = Palettes.All["Wayfarer"].ToArray();
    private int fontSize = 16;
    private double cellWidth, cellHeight, shift;
    private bool animateCursor;
    public event Action<string>? TextEntered;
    public event Action<string>? KeyEntered;
    public static readonly DependencyProperty ScrollOffsetProperty = DependencyProperty.Register(nameof(ScrollOffset), typeof(double), typeof(TerminalView), new FrameworkPropertyMetadata(0.0, FrameworkPropertyMetadataOptions.AffectsRender));
    public double ScrollOffset { get => (double)GetValue(ScrollOffsetProperty); set => SetValue(ScrollOffsetProperty, value); }
    public TerminalView()
    {
        Focusable = true; ClipToBounds = true; SnapsToDevicePixels = true; UseLayoutRounding = true;
        TextOptions.SetTextFormattingMode(this, TextFormattingMode.Display);
        System.Windows.Automation.AutomationProperties.SetName(this, "MajorMUD terminal. Type to send keys directly to the server.");
        Metrics();
    }
    private void Metrics()
    {
        var sample = new FormattedText("M", CultureInfo.InvariantCulture, FlowDirection.LeftToRight, new Typeface("Consolas"), fontSize, Brushes.White, VisualTreeHelper.GetDpi(this).PixelsPerDip);
        cellWidth = Math.Ceiling(sample.WidthIncludingTrailingWhitespace); cellHeight = Math.Ceiling(sample.Height) + 3;
        Width = 80 * cellWidth + 32; Height = 25 * cellHeight + 24;
        glyphs.Clear(); brushes.Clear(); InvalidateMeasure();
    }
    public void SetAppearance(string[] colors, int size)
    {
        palette = colors.ToArray(); fontSize = size; Metrics();
        if (screen is not null) frame = BuildFrame(screen);
        BeginAnimation(ScrollOffsetProperty, null); previous = null; InvalidateVisual();
    }
    protected override void OnDpiChanged(DpiScale oldDpi, DpiScale newDpi)
    { base.OnDpiChanged(oldDpi, newDpi); Metrics(); if (screen is not null) frame = BuildFrame(screen); InvalidateVisual(); }
    private Brush Color(int index, bool background = false, bool bold = false)
    {
        if (index < 0) index = background ? 0 : 7;
        if (!background && bold && index < 8) index += 8;
        if (brushes.TryGetValue(index, out var found)) return found;
        System.Windows.Media.Color color;
        if (index < 16) color = (System.Windows.Media.Color)ColorConverter.ConvertFromString(palette[index]);
        else if (index < 232)
        { int n = index - 16; byte Level(int v) => (byte)(v == 0 ? 0 : 55 + 40 * v); color = System.Windows.Media.Color.FromRgb(Level(n / 36), Level(n / 6 % 6), Level(n % 6)); }
        else if (index < 256) { byte gray = (byte)(8 + 10 * (index - 232)); color = System.Windows.Media.Color.FromRgb(gray, gray, gray); }
        else color = System.Windows.Media.Color.FromRgb((byte)(index >> 16), (byte)(index >> 8), (byte)index);
        var brush = new SolidColorBrush(color); brush.Freeze(); brushes[index] = brush; return brush;
    }
    private DrawingGroup BuildFrame(ScreenSnapshot snapshot)
    {
        var drawing = new DrawingGroup();
        using (DrawingContext dc = drawing.Open())
        {
            dc.DrawRectangle(Color(0), null, new Rect(0, 0, snapshot.Columns * cellWidth, snapshot.Rows * cellHeight));
            for (int y = 0; y < snapshot.Rows; y++) for (int x = 0; x < snapshot.Columns; x++)
            {
                var c = snapshot.Cells[y][x];
                int fg = c.Foreground < 0 ? 7 : c.Foreground, bg = c.Background < 0 ? 0 : c.Background;
                if (c.Bold && fg < 8) fg += 8;
                if (c.Inverse) (fg, bg) = (bg, fg);
                var rect = new Rect(x * cellWidth, y * cellHeight, cellWidth, cellHeight);
                dc.DrawRectangle(Color(bg), null, rect);
                if (c.Hidden || string.IsNullOrWhiteSpace(c.Text)) continue;
                var key = (c.Text, fg, c.Bold, c.Italic, c.Underline);
                if (!glyphs.TryGetValue(key, out var text))
                {
                    var face = new Typeface(new FontFamily("Consolas"), c.Italic ? FontStyles.Italic : FontStyles.Normal, c.Bold ? FontWeights.Bold : FontWeights.Normal, FontStretches.Normal);
                    text = new FormattedText(c.Text, CultureInfo.InvariantCulture, FlowDirection.LeftToRight, face, fontSize, Color(fg), VisualTreeHelper.GetDpi(this).PixelsPerDip);
                    if (c.Underline) text.SetTextDecorations(TextDecorations.Underline);
                    if (glyphs.Count > 4096) glyphs.Clear();
                    glyphs[key] = text;
                }
                dc.PushClip(new RectangleGeometry(rect)); dc.DrawText(text, new Point(rect.X, rect.Y + 1)); dc.Pop();
            }
        }
        drawing.Freeze(); return drawing;
    }
    public void SetSnapshot(ScreenSnapshot snapshot, bool animate = true)
    {
        var old = screen; var oldFrame = frame; screen = snapshot; frame = BuildFrame(snapshot);
        BeginAnimation(ScrollOffsetProperty, null); ScrollOffset = 0; previous = null; animateCursor = false;
        long lines = old is null ? 0 : snapshot.ScrollCount - old.ScrollCount;
        if (animate && oldFrame is not null && lines is > 0 and <= 8 && !snapshot.Text.Any(t => t.Contains("Point Cost Chart")))
        {
            previous = oldFrame; shift = lines * cellHeight; animateCursor = true;
            var animation = new DoubleAnimation(0, shift, TimeSpan.FromMilliseconds(110)) { EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }, FillBehavior = FillBehavior.Stop };
            animation.Completed += (_, _) => { previous = null; animateCursor = false; InvalidateVisual(); };
            BeginAnimation(ScrollOffsetProperty, animation);
        }
        InvalidateVisual();
    }
    protected override void OnRender(DrawingContext dc)
    {
        dc.DrawRectangle(Color(0), null, new Rect(RenderSize));
        dc.PushTransform(new TranslateTransform(16, 12));
        dc.PushClip(new RectangleGeometry(new Rect(0, 0, 80 * cellWidth, 25 * cellHeight)));
        if (frame is not null)
        {
            if (previous is not null)
            {
                dc.PushTransform(new TranslateTransform(0, -ScrollOffset)); dc.DrawDrawing(previous); dc.Pop();
                dc.PushTransform(new TranslateTransform(0, shift - ScrollOffset)); dc.DrawDrawing(frame); dc.Pop();
            }
            else dc.DrawDrawing(frame);
            if (screen is not null && IsKeyboardFocused && !screen.CursorHidden && !animateCursor)
                dc.DrawRectangle(null, new Pen(Color(15), 1), new Rect(screen.CursorX * cellWidth, screen.CursorY * cellHeight, cellWidth, cellHeight));
        }
        else dc.DrawText(new FormattedText("Your next adventure starts here.\n\nChoose a character, then connect.", CultureInfo.CurrentCulture, FlowDirection.LeftToRight, new Typeface("Segoe UI"), 16, Color(7), VisualTreeHelper.GetDpi(this).PixelsPerDip), new Point(36, 80));
        dc.Pop(); dc.Pop();
    }
    protected override void OnMouseDown(MouseButtonEventArgs e) { Focus(); e.Handled = true; }
    protected override void OnGotKeyboardFocus(KeyboardFocusChangedEventArgs e) { base.OnGotKeyboardFocus(e); InvalidateVisual(); }
    protected override void OnLostKeyboardFocus(KeyboardFocusChangedEventArgs e) { base.OnLostKeyboardFocus(e); InvalidateVisual(); }
    protected override void OnTextInput(TextCompositionEventArgs e)
    { if (e.Text.Length > 0 && e.Text.All(c => c >= ' ' && c != '\x7f')) { TextEntered?.Invoke(e.Text); e.Handled = true; } base.OnTextInput(e); }
    protected override void OnPreviewKeyDown(KeyEventArgs e)
    {
        if ((Keyboard.Modifiers & ModifierKeys.Control) != 0)
        {
            if (e.Key == Key.C && screen is not null) { Clipboard.SetText(string.Join('\n', screen.Text)); e.Handled = true; }
            else if (e.Key == Key.V && Clipboard.ContainsText()) { TextEntered?.Invoke(Clipboard.GetText().Replace('\r', ' ').Replace('\n', ' ').Replace("\0", "")); e.Handled = true; }
            return;
        }
        string? key = e.Key switch { Key.Enter => "enter", Key.Back => "backspace", Key.Tab => "tab", Key.Up => "up", Key.Down => "down", Key.Left => "left", Key.Right => "right", Key.Escape => "escape", Key.Delete => "delete", Key.Home => "home", Key.End => "end", _ => null };
        if (key is not null) { KeyEntered?.Invoke(key); e.Handled = true; }
        base.OnPreviewKeyDown(e);
    }
    public static bool SavePng(FrameworkElement element, string path)
    {
        element.UpdateLayout();
        var bitmap = new RenderTargetBitmap(Math.Max(1, (int)Math.Ceiling(element.ActualWidth)), Math.Max(1, (int)Math.Ceiling(element.ActualHeight)), 96, 96, PixelFormats.Pbgra32);
        bitmap.Render(element);
        byte[] pixels = new byte[bitmap.PixelWidth * bitmap.PixelHeight * 4]; bitmap.CopyPixels(pixels, bitmap.PixelWidth * 4, 0);
        // WPF can silently return an entirely transparent bitmap when Windows has no active display.
        // Preserve the raw/cell evidence and report the missing image instead of delivering a blank PNG.
        bool visible = false;
        for (int i = 3; i < pixels.Length; i += 4) if (pixels[i] != 0) { visible = true; break; }
        if (!visible) return false;
        var encoder = new PngBitmapEncoder(); encoder.Frames.Add(BitmapFrame.Create(bitmap));
        using var file = File.Create(path); encoder.Save(file); return true;
    }
}
