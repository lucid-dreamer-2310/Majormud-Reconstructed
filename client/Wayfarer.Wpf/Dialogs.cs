using System.Globalization;
using System.Text.Json;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using Wayfarer.Core;

namespace Wayfarer.Wpf;

public static class Dialogs
{
    public static T Copy<T>(T value) => JsonSerializer.Deserialize<T>(JsonSerializer.Serialize(value, Capture.Json), Capture.Json)!;
    public static void Row(Panel panel, string label, FrameworkElement input)
    {
        var grid = new Grid { Margin = new Thickness(0, 3, 0, 3) };
        grid.ColumnDefinitions.Add(new() { Width = new GridLength(190) }); grid.ColumnDefinitions.Add(new());
        grid.Children.Add(new TextBlock { Text = label, VerticalAlignment = VerticalAlignment.Center, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 0, 12, 0) });
        Grid.SetColumn(input, 1); grid.Children.Add(input); panel.Children.Add(grid);
    }
    public static string? Prompt(Window owner, string title, string label, string initial)
    {
        var window = new Window { Owner = owner, Title = title, Width = 550, SizeToContent = SizeToContent.Height, WindowStartupLocation = WindowStartupLocation.CenterOwner, ResizeMode = ResizeMode.NoResize };
        var panel = new StackPanel { Margin = new Thickness(22) }; var input = new TextBox { Text = initial }; Row(panel, label, input);
        var save = new Button { Content = "Save", IsDefault = true, HorizontalAlignment = HorizontalAlignment.Right, MinWidth = 100 };
        save.Click += (_, _) => { if (!string.IsNullOrWhiteSpace(input.Text)) window.DialogResult = true; }; panel.Children.Add(save); window.Content = panel;
        return window.ShowDialog() == true ? input.Text.Trim() : null;
    }
}

public sealed class RoomAppearanceDialog : Window
{
    public RoomAppearance Result { get; private set; }
    public RoomAppearanceDialog(Window owner, Room room, RoomAppearance current,
        RoomVisualSource? source)
    {
        Owner = owner; Title = "Room appearance · " + room.Name; Width = 680; Height = 580;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        Result = current;
        var panel = new StackPanel { Margin = new Thickness(24) };
        Content = new ScrollViewer { Content = panel, VerticalScrollBarVisibility = ScrollBarVisibility.Auto };
        panel.Children.Add(new TextBlock { Text = room.Name + "  [" + room.Id + "]", FontSize = 20,
            Foreground = new SolidColorBrush(Color.FromRgb(223, 197, 144)), TextWrapping = TextWrapping.Wrap });
        panel.Children.Add(new TextBlock { Text = room.Description, TextWrapping = TextWrapping.Wrap,
            Foreground = new SolidColorBrush(Color.FromRgb(159, 174, 169)), Margin = new Thickness(0, 8, 0, 14) });
        if (source is not null)
            panel.Children.Add(new TextBlock { Text = $"DAT reference: {source.AnsiMapFile} · room type {source.RoomType} · light {source.Light}",
                Foreground = Brushes.SlateGray, TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 0, 0, 12) });
        var terrain = new ComboBox { IsEditable = true, ItemsSource = new[]
            { "unknown", "street", "trail", "interior", "forest", "waterfront", "cave", "dungeon", "crypt", "sewer", "desert", "mountain", "arena" }, Text = current.Terrain };
        Dialogs.Row(panel, "Tile terrain", terrain);
        TextBox Field(string label, string value)
        {
            var field = new TextBox { Text = value };
            Dialogs.Row(panel, label, field);
            return field;
        }
        var floor = Field("Floor material", current.Floor);
        var walls = Field("Walls / boundary", current.Walls);
        var feature = Field("Notable feature", current.Feature);
        var notes = new TextBox { Text = current.Notes, AcceptsReturn = true, Height = 92,
            TextWrapping = TextWrapping.Wrap, VerticalScrollBarVisibility = ScrollBarVisibility.Auto };
        Dialogs.Row(panel, "Artist notes", notes);
        panel.Children.Add(new TextBlock { Text = "This is client art metadata. It does not change exits, visibility, monsters, or other game rules.",
            TextWrapping = TextWrapping.Wrap, Foreground = Brushes.SlateGray, Margin = new Thickness(0, 10, 0, 10) });
        var error = new TextBlock { Foreground = Brushes.Salmon, TextWrapping = TextWrapping.Wrap };
        panel.Children.Add(error);
        var save = new Button { Content = "Save room appearance", IsDefault = true };
        panel.Children.Add(save);
        save.Click += (_, _) =>
        {
            var next = new RoomAppearance(terrain.Text.Trim(), floor.Text.Trim(), walls.Text.Trim(),
                feature.Text.Trim(), notes.Text.Trim(), "manual");
            if (next.Terrain.Length is < 1 or > 40 || next.Floor.Length > 80 ||
                next.Walls.Length > 80 || next.Feature.Length > 80 || next.Notes.Length > 1000)
            { error.Text = "Enter a terrain (1–40 characters); material fields may use 80 and notes 1000 characters."; return; }
            Result = next; DialogResult = true;
        };
    }
}

public sealed class AppearanceDialog : Window
{
    private readonly List<TextBox> colors = [];
    public string[] Colors { get; private set; }
    public int Size { get; private set; }
    public AppearanceDialog(Window owner, CharacterProfile character)
    {
        Owner = owner; Title = "Colors & font"; Width = 610; Height = 750; WindowStartupLocation = WindowStartupLocation.CenterOwner;
        Colors = character.Palette.ToArray(); Size = character.FontSize;
        var panel = new StackPanel { Margin = new Thickness(24) }; Content = new ScrollViewer { Content = panel, VerticalScrollBarVisibility = ScrollBarVisibility.Auto };
        panel.Children.Add(new TextBlock { Text = "Make the terminal yours", FontSize = 22, Foreground = new SolidColorBrush(Color.FromRgb(223, 197, 144)), Margin = new Thickness(0, 0, 0, 15) });
        var presets = new ComboBox { ItemsSource = Palettes.All.Keys }; Dialogs.Row(panel, "Palette preset", presets);
        var font = new TextBox { Text = Size.ToString(CultureInfo.InvariantCulture) }; Dialogs.Row(panel, "Consolas size (10–28)", font);
        string[] names = ["Black / background", "Red", "Green", "Yellow / brown", "Blue", "Magenta", "Cyan", "White / foreground", "Bright black", "Bright red", "Bright green", "Bright yellow", "Bright blue", "Bright magenta", "Bright cyan", "Bright white"];
        for (int i = 0; i < 16; i++)
        {
            var row = new DockPanel(); var swatch = new Border { Width = 36, Margin = new Thickness(8, 4, 0, 4), CornerRadius = new CornerRadius(3), Background = (Brush)new BrushConverter().ConvertFromString(Colors[i])! };
            DockPanel.SetDock(swatch, Dock.Right); row.Children.Add(swatch); var text = new TextBox { Text = Colors[i] }; row.Children.Add(text); colors.Add(text);
            text.TextChanged += (_, _) => { try { swatch.Background = (Brush)new BrushConverter().ConvertFromString(text.Text)!; } catch (FormatException) { } catch (NotSupportedException) { } };
            Dialogs.Row(panel, names[i], row);
        }
        presets.SelectionChanged += (_, _) => { if (presets.SelectedItem is string name) for (int i = 0; i < colors.Count; i++) colors[i].Text = Palettes.All[name][i]; };
        var error = new TextBlock { TextWrapping = TextWrapping.Wrap, Foreground = Brushes.Salmon }; panel.Children.Add(error);
        var save = new Button { Content = "Apply appearance", IsDefault = true, Margin = new Thickness(0, 15, 0, 0) }; panel.Children.Add(save);
        save.Click += (_, _) =>
        {
            try
            {
                var copy = Dialogs.Copy(character); copy.Palette = colors.Select(t => t.Text.Trim()).ToArray(); copy.FontSize = int.Parse(font.Text, CultureInfo.InvariantCulture);
                var server = new ServerProfile { Id = copy.ServerId }; Profiles.Validate(new() { Servers = [server], Characters = [copy] });
                Colors = copy.Palette; Size = copy.FontSize; DialogResult = true;
            }
            catch (Exception e) when (e is ArgumentException or FormatException or OverflowException) { error.Text = e.Message; }
        };
    }
}

public sealed class ProfileDialog : Window
{
    public CharacterProfile Character { get; private set; }
    public ServerProfile Server { get; private set; }
    public string Password { get; private set; } = "";
    public bool ForgetPassword { get; private set; }
    public ProfileDialog(Window owner, Profiles profiles, CharacterProfile? existing)
    {
        Owner = owner; Title = existing is null ? "New character profile" : "Edit character profile"; Width = 680; Height = 820; WindowStartupLocation = WindowStartupLocation.CenterOwner;
        Character = existing is null ? new() { ServerId = profiles.Data.Servers[0].Id } : Dialogs.Copy(existing);
        Server = Dialogs.Copy(profiles.Server(Character));
        var panel = new StackPanel { Margin = new Thickness(24) }; Content = new ScrollViewer { Content = panel, VerticalScrollBarVisibility = ScrollBarVisibility.Auto };
        panel.Children.Add(new TextBlock { Text = Title, FontSize = 22, Margin = new Thickness(0, 0, 0, 16), Foreground = new SolidColorBrush(Color.FromRgb(223, 197, 144)) });
        var servers = new ComboBox(); foreach (var s in profiles.Data.Servers) servers.Items.Add(s); servers.SelectedItem = profiles.Server(Character);
        var serverRow = new DockPanel(); var addServer = new Button { Content = "New server", Margin = new Thickness(8, 3, 0, 3) }; DockPanel.SetDock(addServer, Dock.Right); serverRow.Children.Add(addServer); serverRow.Children.Add(servers); Dialogs.Row(panel, "Server", serverRow);
        TextBox Field(string label, string value) { var box = new TextBox { Text = value }; Dialogs.Row(panel, label, box); return box; }
        var serverName = Field("Server name", Server.Name); var host = Field("Host", Server.Host); var port = Field("Port", Server.Port.ToString());
        var encoding = Field("Encoding", Server.Encoding); var accountPrompt = Field("Account prompt", Server.AccountPrompt); var passwordPrompt = Field("Password prompt", Server.PasswordPrompt); var characterPrompt = Field("Character menu prompt", Server.CharacterPrompt);
        void LoadServer()
        {
            if (servers.SelectedItem is not ServerProfile selected) return;
            Server = Dialogs.Copy(selected); serverName.Text = Server.Name; host.Text = Server.Host; port.Text = Server.Port.ToString(); encoding.Text = Server.Encoding;
            accountPrompt.Text = Server.AccountPrompt; passwordPrompt.Text = Server.PasswordPrompt; characterPrompt.Text = Server.CharacterPrompt;
        }
        servers.SelectionChanged += (_, _) => LoadServer();
        addServer.Click += (_, _) => { var s = new ServerProfile { Name = "New server" }; servers.Items.Add(s); servers.SelectedItem = s; };
        var name = Field("Character profile name", Character.Name); var account = Field("Account", Character.Account);
        var password = new PasswordBox(); Dialogs.Row(panel, "Password (blank keeps saved)", password);
        var forget = new CheckBox { Content = "Forget saved password" }; Dialogs.Row(panel, "", forget);
        var reply = Field("Character menu reply", Character.CharacterReply); var attack = Field("Attack command", Character.AttackPrefix);
        var interval = Field("Attack interval, seconds", Character.AttackInterval.ToString(CultureInfo.InvariantCulture)); var health = Field("Stop automation at HP %", Character.LowHpPercent.ToString());
        panel.Children.Add(new TextBlock { Text = "Passwords are stored in Windows Credential Manager. A profile selects a connection; create the game character after login.", TextWrapping = TextWrapping.Wrap, Foreground = new SolidColorBrush(Color.FromRgb(131, 152, 166)), Margin = new Thickness(0, 12, 0, 12) });
        var error = new TextBlock { TextWrapping = TextWrapping.Wrap, Foreground = Brushes.Salmon }; panel.Children.Add(error);
        var save = new Button { Content = "Save profile", IsDefault = true }; panel.Children.Add(save);
        save.Click += (_, _) =>
        {
            try
            {
                Server.Name = serverName.Text.Trim(); Server.Host = host.Text.Trim(); Server.Port = int.Parse(port.Text, CultureInfo.InvariantCulture); Server.Encoding = encoding.Text.Trim();
                Server.AccountPrompt = accountPrompt.Text; Server.PasswordPrompt = passwordPrompt.Text; Server.CharacterPrompt = characterPrompt.Text;
                Character.ServerId = Server.Id; Character.Name = name.Text.Trim(); Character.Account = account.Text.Trim(); Character.CharacterReply = reply.Text;
                Character.AttackPrefix = attack.Text.Trim(); Character.AttackInterval = double.Parse(interval.Text, CultureInfo.InvariantCulture); Character.LowHpPercent = int.Parse(health.Text, CultureInfo.InvariantCulture);
                Profiles.Validate(new() { Servers = [Server], Characters = [Character] });
                if (Character.Name.Length == 0 || Server.Name.Length == 0) throw new ArgumentException("Enter server and character profile names.");
                Password = password.Password; ForgetPassword = forget.IsChecked == true; DialogResult = true;
            }
            catch (Exception e) when (e is ArgumentException or FormatException or OverflowException) { error.Text = e.Message; }
        };
    }
}
