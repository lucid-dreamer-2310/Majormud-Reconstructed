using System.Collections.ObjectModel;
using System.IO;
using System.Text.Json;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using Line = System.Windows.Shapes.Line;
using System.Windows.Threading;
using Microsoft.Win32;
using Wayfarer.Core;

namespace Wayfarer.Wpf;

public partial class MainWindow : Window
{
    public Profiles Profiles { get; }
    public CharacterProfile Character { get; private set; }
    public Atlas? Atlas { get; private set; }
    public Session? Session { get; private set; }
    public GameAssistant? Assistant { get; private set; }
    private readonly string dataDirectory;
    private readonly DispatcherTimer timer = new() { Interval = TimeSpan.FromMilliseconds(33) };
    private readonly ObservableCollection<string> backlog = [];
    private readonly TaskCompletionSource ready = new();
    public Task Ready => ready.Task;
    private bool busy, polling, populating, closing, closed, loginAccount, loginPassword, loginCharacter;
    private string? password;
    private string directInput = "";
    private long revision = -1, sequence;
    private Route? preview;
    private string? mapCenterId, selectedTileId, observedTileId;
    private const int MapRadius = 4;
    private const double MapStep = 94;
    public MainWindow(string stateDirectory, string dataDirectory)
    {
        Profiles = new(stateDirectory); Character = Profiles.Data.Characters[0]; this.dataDirectory = dataDirectory;
        InitializeComponent(); BacklogList.ItemsSource = backlog;
        Terminal.TextEntered += async text => await Guard(async () =>
        {
            if (Session is not { Connected: true }) return;
            Assistant?.ManualInput(); if (!Session.PasswordMode) directInput += text;
            await Session.SendTextAsync(text);
        });
        Terminal.KeyEntered += async key => await Guard(async () =>
        {
            if (Session is not { Connected: true }) return;
            if (key == "enter") { Assistant?.ManualInput(Session.PasswordMode ? "" : directInput); directInput = ""; }
            else { Assistant?.ManualInput(); if (key == "backspace" && directInput.Length > 0) directInput = directInput[..^1]; }
            await Session.SendKeyAsync(key);
        });
        Loaded += async (_, _) =>
        {
            if (ready.Task.IsCompleted) return;
            try { PopulateProfiles(); await SelectProfileAsync(0); timer.Start(); ready.SetResult(); }
            catch (Exception error) { ready.SetException(error); ShowError(error); }
        };
        timer.Tick += async (_, _) => await PollAsync();
        PreviewKeyDown += (_, e) => { if (e.Key == Key.Escape && Keyboard.Modifiers.HasFlag(ModifierKeys.Control)) { StopAutomation(); e.Handled = true; } };
        Closing += async (_, e) =>
        {
            if (closed) return; e.Cancel = true; if (closing) return; closing = true; timer.Stop();
            try { Assistant?.Stop(); if (Session is not null) await Session.DisposeAsync(); Atlas?.Dispose(); }
            finally { closed = true; _ = Dispatcher.BeginInvoke(Close); }
        };
    }
    private void ShowError(Exception error) { StatusLabel.Text = error.Message; if (IsVisible && !closing) MessageBox.Show(this, error.Message, "Wayfarer", MessageBoxButton.OK, MessageBoxImage.Warning); }
    private async Task Guard(Func<Task> work) { try { await work(); } catch (Exception e) { ShowError(e); } }
    private void Guard(Action work) { try { work(); } catch (Exception e) { ShowError(e); } }
    private void PopulateProfiles()
    {
        populating = true; int index = Math.Max(0, Profiles.Data.Characters.IndexOf(Character));
        ProfileList.ItemsSource = Profiles.Data.Characters.Select(c => c.Name + "\n" + Profiles.Server(c).Name).ToArray();
        ProfileList.SelectedIndex = index; populating = false;
    }
    private void SetBusy(bool value)
    {
        busy = value; bool offline = !value && Session is not { Connected: true };
        ProfileList.IsEnabled = NewProfileButton.IsEnabled = EditProfileButton.IsEnabled = ImportButton.IsEnabled = offline;
        ConnectButton.IsEnabled = !value;
    }
    public async Task SelectProfileAsync(int index)
    {
        if (index < 0 || index >= Profiles.Data.Characters.Count || Session is { Connected: true }) return;
        SetBusy(true);
        try
        {
            if (Session is not null) { await Session.DisposeAsync(); Session = null; }
            Assistant = null; Atlas?.Dispose(); Atlas = null;
            Character = Profiles.Data.Characters[index]; var server = Profiles.Server(Character);
            Terminal.SetAppearance(Character.Palette, Character.FontSize); EndpointLabel.Text = $"{server.Name} · {server.Host}:{server.Port} · {server.Encoding.ToUpperInvariant()} · 80 × 25";
            AttackDescription.Text = $"Command: {Character.AttackPrefix} <target> · interval {Character.AttackInterval:g}s · stop at {Character.LowHpPercent}% HP";
            StatusLabel.Text = "Loading world atlas…";
            string path = Path.Combine(Profiles.DirectoryPath, "worlds", server.Id + ".db");
            Atlas = await Task.Run(() =>
            {
                var atlas = new Atlas(path);
                try { if (atlas.Rooms.Count == 0 && File.Exists(Path.Combine(dataDirectory, "wccmp002.db"))) atlas.Import(dataDirectory); return atlas; }
                catch { atlas.Dispose(); throw; }
            });
            RefreshAtlas(); backlog.Clear(); sequence = 0; revision = -1;
            StatusLabel.Text = $"80 × 25 terminal · {server.Encoding.ToUpperInvariant()} · {Atlas.Rooms.Count:N0} rooms · no local echo";
        }
        finally { SetBusy(false); }
    }
    private async void ProfileChanged(object sender, SelectionChangedEventArgs e) { if (!populating && !busy && IsLoaded) await Guard(() => SelectProfileAsync(ProfileList.SelectedIndex)); }
    public async Task ConnectAsync()
    {
        if (busy) return;
        if (Atlas is null) throw new InvalidOperationException("Load a character profile first.");
        SetBusy(true);
        try
        {
            if (Session is not null) await Session.DisposeAsync();
            var server = Profiles.Server(Character);
            string capture = Path.Combine(Profiles.DirectoryPath, "captures", DateTime.UtcNow.ToString("yyyyMMddTHHmmss-fffffffZ"));
            Session = new(server.Encoding, capture, server.PasswordPrompt); Assistant = new(Session, Atlas, Character);
            password = CredentialStore.Get(Character); loginAccount = loginPassword = loginCharacter = false;
            revision = -1; sequence = 0; backlog.Clear(); directInput = ""; AutoAttackToggle.IsChecked = false;
            await Session.ConnectAsync(server.Host, server.Port); ConnectButton.Content = "Disconnect"; Terminal.Focus();
        }
        finally { SetBusy(false); }
    }
    public async Task DisconnectAsync()
    {
        Assistant?.Stop(); if (Session is not null) await Session.DisconnectAsync(); password = null; SetBusy(false); ConnectButton.Content = "Connect";
    }
    private async void ConnectClick(object sender, RoutedEventArgs e) => await Guard(async () => { if (Session is { Connected: true }) await DisconnectAsync(); else await ConnectAsync(); });
    public async Task SendCommandAsync(string? command = null)
    {
        if (Session is not { Connected: true }) return;
        string text = command ?? (Session.PasswordMode ? SecretInput.Password : CommandInput.Text);
        Assistant?.ManualInput(text); await Session.SendLineAsync(text);
        CommandInput.Clear(); SecretInput.Clear(); directInput = "";
    }
    private async void SendClick(object sender, RoutedEventArgs e) => await Guard(() => SendCommandAsync());
    private async void CommandKeyDown(object sender, KeyEventArgs e) { if (e.Key == Key.Enter) { e.Handled = true; await Guard(() => SendCommandAsync()); } }
    private void CommandChanged(object sender, TextChangedEventArgs e) { if (CommandInput.Text.Length > 0) Assistant?.ManualInput(); else if (directInput.Length == 0) Assistant?.ManualInput(""); }
    public async Task PollAsync()
    {
        if (polling || closing || Session is null || busy) return; polling = true;
        try
        {
            var session = Session;
            ConnectionLabel.Text = session.State.ToUpperInvariant();
            if (!session.Connected) { ConnectButton.Content = "Connect"; SetBusy(false); password = null; }
            var snapshot = session.Snapshot();
            if (snapshot.Revision != revision)
            {
                Terminal.SetSnapshot(snapshot); revision = snapshot.Revision;
                var scroller = FindChild<ScrollViewer>(BacklogList);
                bool tail = scroller is null || scroller.ScrollableHeight - scroller.VerticalOffset < 3;
                foreach (var line in session.LinesAfter(sequence)) { backlog.Add(line.Text); sequence = line.Sequence; }
                while (backlog.Count > 50000) backlog.RemoveAt(0);
                if (tail && backlog.Count > 0) BacklogList.ScrollIntoView(backlog[^1]);
            }
            bool secret = session.PasswordMode;
            bool change = (SecretInput.Visibility == Visibility.Visible) != secret;
            CommandInput.Visibility = secret ? Visibility.Collapsed : Visibility.Visible; SecretInput.Visibility = secret ? Visibility.Visible : Visibility.Collapsed;
            if (change && (CommandInput.IsKeyboardFocused || SecretInput.IsKeyboardFocused)) { if (secret) SecretInput.Focus(); else CommandInput.Focus(); }
            InputHint.Text = secret ? "Password input is hidden and excluded from captures." : "Direct keys in terminal · Tab / arrows select fields · Ctrl+C copies screen";
            if (session.Connected)
            {
                var server = Profiles.Server(Character); string current = string.Join('\n', snapshot.Text).TrimEnd();
                if (!loginAccount && Character.Account.Length > 0 && current.Contains(server.AccountPrompt, StringComparison.OrdinalIgnoreCase))
                { loginAccount = true; await session.SendLineAsync(Character.Account); }
                else if (!loginPassword && loginAccount && secret && !string.IsNullOrEmpty(password))
                { loginPassword = true; await session.SendLineAsync(password, true); password = null; }
                else if (!loginCharacter && loginPassword && server.CharacterPrompt.Length > 0 && Character.CharacterReply.Length > 0 && current.Contains(server.CharacterPrompt, StringComparison.OrdinalIgnoreCase))
                { loginCharacter = true; await session.SendLineAsync(Character.CharacterReply); }
            }
            if (Assistant is not null)
            {
                await Assistant.TickAsync(); var state = Assistant.Observation;
                LocationLabel.Text = state.Title + (state.RoomId is null ? "" : $"  [{state.RoomId}]"); AssistantLabel.Text = Assistant.Message;
                if (state.RoomId is not null && state.RoomId != observedTileId)
                {
                    observedTileId = state.RoomId;
                    if (RoomMapTab.IsSelected) RenderRoomMap(state.RoomId);
                }
                var occupants = state.Occupants.Select(n => n + " · " + Atlas!.Disposition(n)).ToArray();
                if (!OccupantList.Items.Cast<string>().SequenceEqual(occupants)) OccupantList.ItemsSource = occupants;
                if (AutoAttackToggle.IsChecked != Assistant.AutoAttack) AutoAttackToggle.IsChecked = Assistant.AutoAttack;
            }
            if (session.Error.Length > 0) StatusLabel.Text = session.Error;
        }
        catch (Exception error) { Assistant?.Stop("Automation stopped: " + error.Message); StatusLabel.Text = error.Message; }
        finally { polling = false; }
    }
    private static T? FindChild<T>(DependencyObject root) where T : DependencyObject
    {
        for (int i = 0; i < VisualTreeHelper.GetChildrenCount(root); i++)
        { var child = VisualTreeHelper.GetChild(root, i); if (child is T typed) return typed; var nested = FindChild<T>(child); if (nested is not null) return nested; }
        return null;
    }
    public void StopAutomation() { Assistant?.Stop(); AutoAttackToggle.IsChecked = false; }
    private void StopClick(object sender, RoutedEventArgs e) => StopAutomation();
    private void AttackChanged(object sender, RoutedEventArgs e) { if (Assistant is not null) Assistant.AutoAttack = AutoAttackToggle.IsChecked == true; }
    private void RefreshAtlas()
    {
        if (Atlas is null) return;
        RoomList.ItemsSource = Atlas.Search(RoomSearch.Text); LandmarkList.ItemsSource = Atlas.Landmarks(); RefreshMonsters(); preview = null; RoutePreviewText.Clear();
        mapCenterId = null; selectedTileId = null; observedTileId = null;
        if (RoomMapTab.IsSelected) RenderRoomMap();
    }
    private void TerminalTabsSelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (ReferenceEquals(e.Source, TerminalTabs) && RoomMapTab.IsSelected &&
            mapCenterId is null && Atlas is not null) RenderRoomMap();
    }
    private static Brush TileBrush(string terrain) => terrain.ToLowerInvariant() switch
    {
        "street" => new SolidColorBrush(Color.FromRgb(55, 77, 91)),
        "trail" => new SolidColorBrush(Color.FromRgb(77, 83, 64)),
        "forest" => new SolidColorBrush(Color.FromRgb(42, 79, 58)),
        "waterfront" => new SolidColorBrush(Color.FromRgb(30, 80, 101)),
        "cave" => new SolidColorBrush(Color.FromRgb(76, 75, 71)),
        "dungeon" => new SolidColorBrush(Color.FromRgb(64, 68, 79)),
        "crypt" => new SolidColorBrush(Color.FromRgb(82, 65, 87)),
        "sewer" => new SolidColorBrush(Color.FromRgb(69, 77, 54)),
        "desert" => new SolidColorBrush(Color.FromRgb(118, 91, 54)),
        "mountain" => new SolidColorBrush(Color.FromRgb(88, 94, 102)),
        "arena" => new SolidColorBrush(Color.FromRgb(110, 75, 54)),
        "interior" => new SolidColorBrush(Color.FromRgb(89, 66, 55)),
        _ => new SolidColorBrush(Color.FromRgb(40, 53, 62))
    };
    private void RenderRoomMap(string? center = null)
    {
        if (Atlas is null || Atlas.Rooms.Count == 0) return;
        center ??= mapCenterId ?? Assistant?.Observation.RoomId ??
            (Atlas.Rooms.ContainsKey("1:2140") ? "1:2140" : Atlas.Rooms.Keys.First());
        if (!Atlas.Rooms.ContainsKey(center)) return;
        mapCenterId = center;
        if (selectedTileId is null || !Atlas.Rooms.ContainsKey(selectedTileId)) selectedTileId = center;
        var layout = Atlas.GenerateRoomTiles(center, MapRadius);
        var byId = layout.Tiles.ToDictionary(tile => tile.RoomId);
        if (!byId.ContainsKey(selectedTileId)) selectedTileId = center;
        RoomMapCanvas.Width = RoomMapCanvas.Height = (MapRadius * 2 + 1) * MapStep;
        RoomMapCanvas.Children.Clear();
        double At(int position) => (position + MapRadius) * MapStep + MapStep / 2;
        foreach (var edge in layout.Placed)
        {
            var source = byId[edge.Source]; var target = byId[edge.Target];
            RoomMapCanvas.Children.Add(new Line
            {
                X1 = At(source.X), Y1 = At(source.Y), X2 = At(target.X), Y2 = At(target.Y),
                Stroke = edge.Enabled ? Brushes.DarkSeaGreen : Brushes.DarkGoldenrod,
                StrokeThickness = 4, SnapsToDevicePixels = true
            });
        }
        foreach (var tile in layout.Tiles)
        {
            bool current = tile.RoomId == Assistant?.Observation.RoomId;
            bool selected = tile.RoomId == selectedTileId;
            var label = new StackPanel { Margin = new Thickness(5, 4, 5, 4) };
            label.Children.Add(new TextBlock { Text = tile.RoomId, FontSize = 10, Foreground = Brushes.LightGray });
            label.Children.Add(new TextBlock { Text = tile.Name, TextWrapping = TextWrapping.Wrap,
                TextTrimming = TextTrimming.CharacterEllipsis, MaxHeight = 48, FontSize = 11,
                FontWeight = selected ? FontWeights.SemiBold : FontWeights.Normal });
            var border = new Border
            {
                Width = MapStep - 10, Height = MapStep - 10, CornerRadius = new CornerRadius(5),
                Background = TileBrush(tile.Appearance.Terrain),
                BorderBrush = current ? Brushes.Gold : selected ? Brushes.WhiteSmoke : Brushes.SlateGray,
                BorderThickness = new Thickness(current || selected ? 2 : 1),
                Child = label, Cursor = Cursors.Hand,
                ToolTip = $"{tile.Name} [{tile.RoomId}]\nAppearance: {tile.Appearance.Terrain} ({tile.Appearance.Source})\nFloor: {tile.Appearance.Floor}\nWalls: {tile.Appearance.Walls}\nFeature: {tile.Appearance.Feature}\n{Atlas.Rooms[tile.RoomId].Description}"
            };
            border.MouseLeftButtonUp += (_, _) => { selectedTileId = tile.RoomId; RenderRoomMap(mapCenterId); };
            Canvas.SetLeft(border, At(tile.X) - border.Width / 2);
            Canvas.SetTop(border, At(tile.Y) - border.Height / 2);
            RoomMapCanvas.Children.Add(border);
        }
        MapSummary.Text = $"{layout.Tiles.Count} rooms · {layout.Unplaced.Count} unplaced links · center {center}";
        MapUnplacedList.ItemsSource = layout.Unplaced.Select(exit =>
            $"{exit.Source} {exit.Direction} → {exit.Target}: {exit.Reason}").ToArray();
        var selectedRoom = Atlas.Rooms[selectedTileId];
        var appearance = Atlas.Appearance(selectedTileId);
        MapSelection.Text = $"{selectedRoom.Name} [{selectedTileId}] · {appearance.Terrain} ({appearance.Source})" +
            (appearance.Feature.Length == 0 ? "" : $" · {appearance.Feature}");
    }
    private void MapCurrentClick(object sender, RoutedEventArgs e) => Guard(() =>
    {
        if (Assistant?.Observation.RoomId is string id) { selectedTileId = id; RenderRoomMap(id); }
    });
    private void MapCenterClick(object sender, RoutedEventArgs e) => Guard(() =>
    {
        if (selectedTileId is not null) RenderRoomMap(selectedTileId);
    });
    private void MapExportClick(object sender, RoutedEventArgs e) => Guard(() =>
    {
        if (Atlas is null || mapCenterId is null) return;
        var dialog = new SaveFileDialog { Filter = "Room tile JSON|*.json", FileName = $"room-tiles-{mapCenterId.Replace(':', '-')}.json" };
        if (dialog.ShowDialog(this) != true) return;
        var layout = Atlas.GenerateRoomTiles(mapCenterId, MapRadius);
        File.WriteAllText(dialog.FileName, JsonSerializer.Serialize(layout,
            new JsonSerializerOptions { WriteIndented = true }));
        StatusLabel.Text = "Saved " + dialog.FileName;
    });
    private void MapEditClick(object sender, RoutedEventArgs e) => Guard(() =>
    {
        if (Atlas is null || selectedTileId is null) return;
        var dialog = new RoomAppearanceDialog(this, Atlas.Rooms[selectedTileId],
            Atlas.Appearance(selectedTileId), Atlas.VisualSource(selectedTileId));
        if (dialog.ShowDialog() != true) return;
        Atlas.SetAppearance(selectedTileId, dialog.Result);
        RenderRoomMap(mapCenterId);
    });
    private void MapClearClick(object sender, RoutedEventArgs e) => Guard(() =>
    {
        if (Atlas is null || selectedTileId is null) return;
        Atlas.ClearAppearance(selectedTileId);
        RenderRoomMap(mapCenterId);
    });
    private void RoomSearchChanged(object sender, TextChangedEventArgs e) { if (Atlas is not null) RoomList.ItemsSource = Atlas.Search(RoomSearch.Text); }
    private void OrientClick(object sender, RoutedEventArgs e) => Guard(() => { if (RoomList.SelectedItem is Room room) Assistant?.Orient(room.Id); });
    private void LandmarkChanged(object sender, SelectionChangedEventArgs e)
    {
        if (LandmarkList.SelectedItem is Landmark landmark && Atlas?.Rooms.TryGetValue(landmark.RoomId, out var room) == true)
        { RoomSearch.Text = room.Id; RoomList.SelectedItem = room; }
    }
    private void BookmarkClick(object sender, RoutedEventArgs e) => Guard(() =>
    {
        string? id = Assistant?.Observation.RoomId ?? (RoomList.SelectedItem as Room)?.Id;
        if (id is null || Atlas is null) throw new InvalidOperationException("Identify a room before bookmarking it.");
        string? name = Dialogs.Prompt(this, "Bookmark landmark", "Name", Atlas.Rooms[id].Name);
        if (name is not null) { Atlas.Bookmark(name, id); LandmarkList.ItemsSource = Atlas.Landmarks(); }
    });
    private void PlanClick(object sender, RoutedEventArgs e) => Guard(() =>
    {
        if (Atlas is null || Assistant?.Observation.RoomId is not string id || RoomList.SelectedItem is not Room destination) throw new InvalidOperationException("Identify your current room and select a destination.");
        string policy = ((ComboBoxItem)PolicyList.SelectedItem).Content.ToString()!;
        preview = Atlas.Plan(id, destination.Id, policy);
        RoutePreviewText.Text = $"{preview.Edges.Count} moves · threat {preview.Risk:g}\n\n" + string.Join('\n', preview.Edges.Select((edge, i) => $"{i + 1}. {edge.Command} → {Atlas.Rooms[edge.Target].Name}"));
    });
    private void TravelClick(object sender, RoutedEventArgs e) => Guard(() => { if (preview is null) throw new InvalidOperationException("Preview a route first."); Assistant?.BeginRoute(preview); });
    private void RefreshMonsters()
    {
        if (Atlas is null) return;
        MonsterList.ItemsSource = Atlas.KnownNames.Where(n => n.Contains(MonsterSearch.Text.Trim(), StringComparison.OrdinalIgnoreCase)).Order().Take(150).ToArray();
    }
    private void MonsterSearchChanged(object sender, TextChangedEventArgs e) => RefreshMonsters();
    private void MonsterChanged(object sender, SelectionChangedEventArgs e)
    {
        if (MonsterList.SelectedItem is string name && Atlas is not null)
            DispositionList.SelectedIndex = Array.IndexOf(new[] { "hostile", "neutral", "conditional", "unknown" }, Atlas.Disposition(name));
    }
    private void ClassificationClick(object sender, RoutedEventArgs e) => Guard(() =>
    {
        if (MonsterList.SelectedItem is string name && Atlas is not null)
        { Atlas.SetDisposition(name, ((ComboBoxItem)DispositionList.SelectedItem).Content.ToString()!); StatusLabel.Text = "Classification saved for this server."; }
    });
    private void AppearanceClick(object sender, RoutedEventArgs e) => Guard(() =>
    {
        var dialog = new AppearanceDialog(this, Character);
        if (dialog.ShowDialog() == true) { Character.Palette = dialog.Colors; Character.FontSize = dialog.Size; Profiles.Save(); Terminal.SetAppearance(Character.Palette, Character.FontSize); }
    });
    private async Task EditProfileAsync(bool create)
    {
        var dialog = new ProfileDialog(this, Profiles, create ? null : Character);
        if (dialog.ShowDialog() != true) return;
        var oldServer = Profiles.Data.Servers.FindIndex(s => s.Id == dialog.Server.Id);
        if (oldServer < 0) Profiles.Data.Servers.Add(dialog.Server); else Profiles.Data.Servers[oldServer] = dialog.Server;
        int index = create ? Profiles.Data.Characters.Count : Profiles.Data.Characters.IndexOf(Character);
        if (create) Profiles.Data.Characters.Add(dialog.Character); else Profiles.Data.Characters[index] = dialog.Character;
        Profiles.Save();
        if (dialog.ForgetPassword) CredentialStore.Forget(dialog.Character);
        else if (dialog.Password.Length > 0) CredentialStore.Set(dialog.Character, dialog.Password);
        Character = dialog.Character; PopulateProfiles(); await SelectProfileAsync(index);
    }
    private async void NewProfileClick(object sender, RoutedEventArgs e) => await Guard(() => EditProfileAsync(true));
    private async void EditProfileClick(object sender, RoutedEventArgs e) => await Guard(() => EditProfileAsync(false));
    private async void ImportClick(object sender, RoutedEventArgs e) => await Guard(async () =>
    {
        var dialog = new OpenFolderDialog { Title = "Choose converted DAT directory" }; if (dialog.ShowDialog(this) != true || Atlas is null) return;
        SetBusy(true); timer.Stop();
        try { var counts = await Task.Run(() => Atlas.Import(dialog.FolderName)); RefreshAtlas(); StatusLabel.Text = $"Imported {counts.Rooms:N0} rooms, {counts.Exits:N0} exits, {counts.Monsters:N0} monsters."; }
        finally { SetBusy(false); timer.Start(); }
    });
    public bool SaveScreens(string name, string? directory = null)
    {
        if (Session?.Capture is null) throw new InvalidOperationException("Connect before saving a screen.");
        directory ??= Session.Capture.DirectoryPath; Directory.CreateDirectory(directory);
        Session.SaveSnapshot(name); Terminal.SetSnapshot(Session.Snapshot(), false); UpdateLayout();
        bool terminal = TerminalView.SavePng(Terminal, Path.Combine(directory, name + ".png"));
        bool desktop = TerminalView.SavePng(this, Path.Combine(directory, name + "-desktop.png"));
        StatusLabel.Text = terminal && desktop ? "Saved " + Path.Combine(directory, name + "-desktop.png") : "Screen data saved. PNG capture is unavailable in this display session.";
        return terminal && desktop;
    }
    private void SaveScreenClick(object sender, RoutedEventArgs e) => Guard(() => { SaveScreens("screen-" + DateTime.Now.ToString("HHmmss")); });
    private void ExportClick(object sender, RoutedEventArgs e) => Guard(() =>
    {
        if (Session is null) return; var dialog = new SaveFileDialog { Filter = "Text files|*.txt", FileName = "wayfarer-backlog.txt" };
        if (dialog.ShowDialog(this) == true) File.WriteAllText(dialog.FileName, Session.Backlog());
    });
    private void LatestClick(object sender, RoutedEventArgs e) { if (backlog.Count > 0) BacklogList.ScrollIntoView(backlog[^1]); }
    private void FindClick(object sender, RoutedEventArgs e)
    {
        if (FindInput.Text.Length == 0 || backlog.Count == 0) return;
        int start = BacklogList.SelectedIndex + 1;
        for (int i = 0; i < backlog.Count; i++)
        {
            int at = (start + i) % backlog.Count;
            if (!backlog[at].Contains(FindInput.Text, StringComparison.OrdinalIgnoreCase)) continue;
            BacklogList.SelectedIndex = at; BacklogList.ScrollIntoView(backlog[at]); return;
        }
        StatusLabel.Text = "No matching backlog line.";
    }
    private void FindKeyDown(object sender, KeyEventArgs e) { if (e.Key == Key.Enter) { FindClick(sender, e); e.Handled = true; } }
    private void BacklogKeyDown(object sender, KeyEventArgs e)
    { if (e.Key == Key.C && Keyboard.Modifiers.HasFlag(ModifierKeys.Control)) { Clipboard.SetText(string.Join('\n', BacklogList.SelectedItems.Cast<string>())); e.Handled = true; } }
}
