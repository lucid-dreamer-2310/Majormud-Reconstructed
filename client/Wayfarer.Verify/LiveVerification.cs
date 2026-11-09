using System.Diagnostics;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Windows;
using System.Windows.Input;
using Wayfarer.Core;
using Wayfarer.Wpf;

namespace Wayfarer.Verify;

public static class LiveVerification
{
    public static async Task RunAsync(string root)
    {
        string output = Path.Combine(root, "build", "wpf-verification",
                                    DateTime.UtcNow.ToString("yyyyMMddTHHmmss-fffffffZ"));
        Directory.CreateDirectory(output);
        var probe = new TcpListener(IPAddress.Loopback, 0);
        probe.Start();
        int port = ((IPEndPoint)probe.LocalEndpoint).Port;
        probe.Stop();
        string serverDirectory = Path.Combine(root, "build", "windows");
        if (!File.Exists(Path.Combine(serverDirectory, "wgserver.exe")))
        {
            serverDirectory = Path.Combine(root, "build");
        }
        var info = new ProcessStartInfo(Path.Combine(serverDirectory, "wgserver.exe"))
        {
            WorkingDirectory = root,
            UseShellExecute = false,
            CreateNoWindow = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true
        };
        foreach (string arg in new[]
        {
            "--dll", Path.Combine(serverDirectory, "wccmmud.dll"),
            "--dat-dir", Path.Combine(root, "server/dats/v1.11p"),
            "--bind", "127.0.0.1", "--port", port.ToString(), "--seed", "7",
            "--combat-tick-ms", "150", "--test-commands"
        }) info.ArgumentList.Add(arg);
        info.Environment["WCCMMUD_PLAYER_STATE_DIR"] = Path.Combine(output, "player-state");
        using var server = Process.Start(info) ?? throw new InvalidOperationException("Could not start local host.");
        Task<string> stdout = server.StandardOutput.ReadToEndAsync();
        Task<string> stderr = server.StandardError.ReadToEndAsync();
        var window = new MainWindow(Path.Combine(output, "client-state"), Path.Combine(root, "server/dats/v1.11p"))
        { ShowActivated = false, ShowInTaskbar = false, WindowStartupLocation = WindowStartupLocation.Manual, Left = 0, Top = 0 };
        var screens = new List<object>(); bool renderingVerified = true;
        var fixtures = new[] { "@test level 2", "@test monster 1", "@test teleport 1 2147" };
        window.Show();
        async Task Wait(string text, Mark? mark = null, double timeout = 15)
        {
            if (window.Session is null) throw new InvalidOperationException("No session.");
            await window.Session.WaitForAsync(text, timeout, mark); await Task.Delay(130); await window.PollAsync();
        }
        async Task Command(string text, string expected, double timeout = 15)
        {
            Mark mark = window.Session!.Mark();
            // Use the same command action as the WPF Send/Enter event, including password masking.
            await window.SendCommandAsync(text); await Wait(expected, mark, timeout);
        }
        async Task Key(Key key, string expected = "Stat:")
        {
            var mark = window.Session!.Mark();
            window.Terminal.RaiseEvent(new KeyEventArgs(Keyboard.PrimaryDevice, PresentationSource.FromVisual(window.Terminal), Environment.TickCount, key) { RoutedEvent = Keyboard.PreviewKeyDownEvent });
            await Wait(expected, mark);
        }
        void Screenshot(string name)
        {
            bool png = window.SaveScreens(name, output); renderingVerified &= png; var screen = window.Session!.Snapshot();
            UnitTests.Check(!screen.Text.Any(t => t.Contains('\b') || t.Contains('\ufffd')), "Invalid display character in " + name);
            UnitTests.Check(screen.Unsupported.Length == 0, "Unsupported terminal command: " + string.Join(", ", screen.Unsupported));
            screens.Add(new { name, png, screen.CursorX, screen.CursorY, screen.Columns, screen.Rows });
            Console.WriteLine("PASS live " + name + (png ? " + WPF pixels" : " (PNG unavailable in current display session)"));
        }
        void CheckFrame()
        {
            var s = window.Session!.Snapshot(); UnitTests.Check(s.Text[1].Substring(56, 16) == "Point Cost Chart", "Chart shifted");
            for (int row = 2; row < 13; row++) UnitTests.Check(s.Text[row][78] == '│', "Frame not aligned at row " + row);
        }
        try
        {
            await window.Ready;
            var end = Stopwatch.StartNew();
            while (true)
            {
                if (server.HasExited) throw new InvalidOperationException("Local host exited: " + await stderr);
                try { using var tcp = new TcpClient(); await tcp.ConnectAsync(IPAddress.Loopback, port); break; }
                catch (SocketException) { if (end.Elapsed.TotalSeconds > 15) throw; await Task.Delay(100); }
            }
            int profileIndex = window.Profiles.Data.Characters.FindIndex(c => window.Profiles.Server(c).AccountPrompt == "Account name:");
            window.Profiles.Server(window.Profiles.Data.Characters[profileIndex]).Port = port;
            window.Profiles.Save(); await window.SelectProfileAsync(profileIndex); await window.ConnectAsync();
            await Wait("Account name:"); await Command("wayfarer", "Password:"); UnitTests.Check(window.Session!.PasswordMode, "Password not detected");
            await Command("local-test-password", "Create a new character?"); await Command("y", "Character name:"); await Command("Mira Vale", "Race:"); await Command("1", "Class:"); await Command("1", "Stat:");
            CheckFrame(); Screenshot("editor-before"); string before = JsonSerializer.Serialize(window.Session.Snapshot().Cells);
            await Key(System.Windows.Input.Key.Tab); UnitTests.Check(JsonSerializer.Serialize(window.Session.Snapshot().Cells) != before, "Tab did not change selection"); await Key(System.Windows.Input.Key.Up);
            foreach (char letter in "Aster")
            {
                var composition = new TextComposition(InputManager.Current, window.Terminal, letter.ToString());
                window.Terminal.RaiseEvent(new TextCompositionEventArgs(Keyboard.PrimaryDevice, composition) { RoutedEvent = TextCompositionManager.TextInputEvent }); await Task.Delay(10);
            }
            await Key(System.Windows.Input.Key.Enter); UnitTests.Check(window.Session.Snapshot().Text[3].Contains("Aster"), "Direct WPF text input did not edit name");
            await Command("hairlen next", "Stat:"); Screenshot("editor-after");
            await Command("save", "Newhaven, Village Entrance"); await Wait("[HP="); await Command("look", "Obvious exits:"); await Command("exits", "Obvious exits:");
            UnitTests.Check(window.Session.Backlog().Contains("north") && !window.Session.Backlog().Contains('\b'), "Backspace leaked to backlog"); Screenshot("room");
            await Command("status", "Exp:"); Screenshot("status");
            await Command("north", "Newhaven, Weapons Shop"); await Command("buy club", "You just bought club"); await Command("wield club", "[HP="); await Command("south", "Newhaven, Village Entrance");
            await Command("south", "Newhaven, Armour Shop"); await Command("buy padded vest", "You just bought padded vest"); await Command("wear padded vest", "[HP="); await Command("north", "Newhaven, Village Entrance");
            UnitTests.Check(window.Assistant!.Observation.RoomId == "1:2140", "Room not recognized");
            await Command(fixtures[0], "[HP="); window.Assistant.BeginRoute(window.Atlas!.Plan("1:2140", "1:2150")); await Wait("Newhaven, Arena"); await Task.Delay(300);
            UnitTests.Check(window.Assistant.Observation.RoomId == "1:2150", "Travel failed"); Screenshot("arena");
            await Command(fixtures[1], "[Test] Summoned"); await Command("look", "Obvious exits:"); window.AutoAttackToggle.IsChecked = true;
            await Wait("*Combat Engaged*"); await Wait("damage!", timeout: 40); await Wait("*Combat Off*", timeout: 40); Screenshot("combat"); window.StopAutomation();
            await Command("status", "Exp:"); Screenshot("final-status"); await Command(fixtures[2], "Newhaven, Adventurer's Guild"); await Command("train stats", "Stat:"); CheckFrame(); Screenshot("train-stats");
            await Command("save", "[HP="); string cells = JsonSerializer.Serialize(window.Session.Snapshot().Cells);
            var colors = window.Character.Palette.ToArray(); colors[2] = "#7fff00"; window.Terminal.SetAppearance(colors, 18); window.Width = 1550; window.Height = 970; await Task.Delay(200);
            Screenshot("custom-palette"); UnitTests.Check(cells == JsonSerializer.Serialize(window.Session.Snapshot().Cells), "Appearance changed terminal state");
            string capture = window.Session.Capture!.DirectoryPath;
            window.Character.Account = "wayfarer"; window.Character.Name = "Aster Vale"; window.Profiles.Save(); CredentialStore.Set(window.Character, "local-test-password");
            await window.DisconnectAsync(); await Task.Delay(200); await window.ConnectAsync(); await Wait("Welcome back, Aster Vale."); await Wait("[HP="); Screenshot("profile-login");
            await using (var cli = new Session(capturePath: Path.Combine(output, "independent-session")))
            { await cli.ConnectAsync(port: port); await cli.WaitForAsync("Account name:"); cli.SaveSnapshot("login"); }
            foreach (string dir in new[] { capture, window.Session.Capture!.DirectoryPath })
                foreach (string file in Directory.GetFiles(dir))
                {
                    using var input = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
                    using var bytes = new MemoryStream(); input.CopyTo(bytes);
                    UnitTests.Check(!Encoding.UTF8.GetString(bytes.ToArray()).Contains("local-test-password"), "Password in " + file);
                    if (Path.GetFileName(file) == "events.jsonl")
                    {
                        foreach (string line in Encoding.UTF8.GetString(bytes.ToArray()).Split('\n', StringSplitOptions.RemoveEmptyEntries))
                        {
                            using var entry = JsonDocument.Parse(line);
                            if (entry.RootElement.TryGetProperty("base64", out var encoded))
                                UnitTests.Check(!Encoding.UTF8.GetString(Convert.FromBase64String(encoded.GetString()!)).Contains("local-test-password"), "Password in encoded capture event");
                        }
                    }
                }
            var hashes = Directory.EnumerateFiles(Path.Combine(root, "client"), "*", SearchOption.AllDirectories)
                .Where(p => new[] { ".cs", ".xaml", ".csproj" }.Contains(Path.GetExtension(p)) && !p.Contains("\\obj\\") && !p.Contains("\\bin\\"))
                .Order().ToDictionary(p => Path.GetRelativePath(root, p), p => Convert.ToHexStringLower(SHA256.HashData(File.ReadAllBytes(p))));
            var report = new
            {
                passed = renderingVerified,
                functional_passed = true,
                rendering_verified = renderingVerified,
                screens,
                fixture_commands = fixtures,
                capture,
                port,
                source_hashes = hashes,
                server_hashes = new[] { "wgserver.exe", "wccmmud.dll" }.ToDictionary(
                    name => name,
                    name => Convert.ToHexStringLower(SHA256.HashData(
                        File.ReadAllBytes(Path.Combine(serverDirectory, name)))))
            };
            File.WriteAllText(Path.Combine(output, "report.json"), JsonSerializer.Serialize(report, Capture.Json));
            Console.WriteLine("Live functional verification passed. Rendering verified: " + renderingVerified + ". Evidence: " + output);
        }
        catch (Exception error)
        {
            try { if (window.Session is not null) window.SaveScreens("failure", output); } catch (Exception captureError) { Console.Error.WriteLine(captureError.Message); }
            File.WriteAllText(Path.Combine(output, "report.json"), JsonSerializer.Serialize(new { passed = false, error = error.ToString(), screens }, Capture.Json));
            Console.Error.WriteLine("Failed live evidence: " + output); throw;
        }
        finally
        {
            CredentialStore.Forget(window.Character); await window.DisconnectAsync(); window.Close();
            if (!server.HasExited) server.Kill(true); await server.WaitForExitAsync();
            await File.WriteAllTextAsync(Path.Combine(output, "server.log"), await stdout + await stderr);
        }
    }
}
