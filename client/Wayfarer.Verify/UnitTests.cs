using System.IO;
using System.Diagnostics;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using Wayfarer.Core;
using Wayfarer.Terminal;
using Wayfarer.Wpf;

namespace Wayfarer.Verify;

public static class UnitTests
{
    public static void Check(bool result, string message) { if (!result) throw new InvalidOperationException(message); }
    private static byte[] Bytes(string text) => TerminalScreen.GetEncoding("cp437").GetBytes(text);
    private static string Cells(TerminalScreen t) => JsonSerializer.Serialize(t.Snapshot().Cells);
    public static async Task RunAsync(string root)
    {
        string output = Path.Combine(root, "build", "wpf-tests", DateTime.UtcNow.ToString("yyyyMMddTHHmmss-fffffffZ")); Directory.CreateDirectory(output);
        int passed = 0; List<string> skipped = [];
        void Test(string name, Action action)
        {
            try { action(); passed++; Console.WriteLine("PASS " + name); }
            catch (RenderingUnavailableException) { skipped.Add(name); Console.WriteLine("SKIP " + name + ": no active WPF display surface"); }
        }
        async Task AsyncTest(string name, Func<Task> action) { await action(); passed++; Console.WriteLine("PASS " + name); }
        Test("Room tiles retain collisions and non-grid connections", () => RoomTileVerification.Topology(output));
        Test("Room appearances persist across source import and reopen", () => RoomTileVerification.Appearance(root, output));
        Test("Telnet every packet boundary, escaped IAC, TTYPE, NAWS", () =>
        {
            byte[] wire = [.. Encoding.ASCII.GetBytes("hello"), 255, 251, 1, 255, 251, 3, 255, 253, 24, 255, 250, 24, 1, 255, 240, 255, 253, 31, 255, 251, 42, 255, 255, .. Encoding.ASCII.GetBytes("world")];
            for (int n = 1; n < wire.Length; n++)
            {
                var t = new TelnetParser(); var a = t.Feed(wire.AsSpan(0, n)); var b = t.Feed(wire.AsSpan(n));
                Check(a.Data.Concat(b.Data).SequenceEqual(new byte[] { 104, 101, 108, 108, 111, 255, 119, 111, 114, 108, 100 }), "IAC data corrupted");
                string reply = Convert.ToHexString(a.Reply.Concat(b.Reply).ToArray());
                Check(reply.Contains("FFFD01") && reply.Contains("FFFE2A") && reply.Contains("5654313030") && reply.Contains("00500019"), "Missing negotiation response");
            }
        });
        Test("Repeated negotiation and oversized subnegotiation are bounded", () =>
        {
            var t = new TelnetParser(); Check(t.Feed([255, 251, 1]).Reply.Length > 0, "No WILL response");
            for (int i = 0; i < 200; i++) Check(t.Feed([255, 251, 1]).Reply.Length == 0, "Negotiation loop");
            t.Feed([255, 250]); t.Feed(new byte[10000]); Check(t.Feed([255, 240, 65]).Data.SequenceEqual(new byte[] { 65 }), "Subnegotiation overflow leaked");
        });
        Test("CP437 backspace applies cursor motion", () =>
        {
            var t = new TerminalScreen(); foreach (byte b in Bytes("Obvious exits: n \borth, u \bp\r\n")) t.Feed([b]);
            Check(t.Snapshot().Text[0].TrimEnd() == "Obvious exits: north, up", "Backspace not applied");
            Check(t.LinesAfter()[0].Text == "Obvious exits: north, up" && !t.TextSince().Contains('\b'), "Backlog contains control bytes");
        });
        Test("ANSI colors, inverse, erase, tabs and CP437 box drawing", () =>
        {
            var t = new TerminalScreen(); t.Feed(Bytes("abc\rXY\x1b[2;5H\x1b[7m┌─┐\x1b[0m"));
            Check(t.Snapshot().Text[0].StartsWith("XYc") && t.Snapshot().Text[1].Substring(4, 3) == "┌─┐" && t.Snapshot().Cells[1][4].Inverse, "ANSI state mismatch");
            t.Feed(Bytes("\x1b[2J\x1b[HA\tB")); Check(t.Snapshot().Text[0][8] == 'B', "Wrong tab stop");
            t.Feed(Bytes("\x1b[38;2;1;2;3mZ\x1b[48;5;123mY")); Check(t.Snapshot().Cells[0][9].Foreground == 0x1010203 && t.Snapshot().Cells[0][10].Background == 123, "Extended color mismatch");
        });
        string editorCapture = Path.Combine(root, "reconstruction", "evidence", "gameplay",
                                            "character-editor-20261002T021811Z", "character-editor.ansi");
        if (File.Exists(editorCapture))
        {
            Test("Original character editor replay at random TCP boundaries", () =>
            {
                byte[] capture = File.ReadAllBytes(editorCapture);
                var whole = new TerminalScreen(); whole.Feed(capture);
                var parts = new TerminalScreen(); var random = new Random(123);
                for (int i = 0; i < capture.Length;)
                {
                    int count = Math.Min(random.Next(1, 23), capture.Length - i);
                    parts.Feed(capture.AsSpan(i, count)); i += count;
                }
                Check(Cells(whole) == Cells(parts), "Packet boundaries changed cells");
                var s = whole.Snapshot(); Check(s.Text.All(row => row.Length == 80), "Wrong grid width");
                Check(s.Text[1].Substring(56, 16) == "Point Cost Chart", "Chart shifted");
                for (int y = 2; y < 13; y++)
                {
                    Check(s.Text[y][52] == '│' && s.Text[y][78] == '│', "Frame shifted");
                }
                Check(s.Cells[3][22].Background == 7, "Selection background changed");
                Check(s.Unsupported.Length == 0,
                      "Unsupported reference escapes: " + string.Join(", ", s.Unsupported));
                File.WriteAllText(Path.Combine(output, "reference-editor.json"),
                                  JsonSerializer.Serialize(s, Capture.Json));
            });
        }
        else
        {
            const string testName = "Original character editor replay at random TCP boundaries";
            skipped.Add(testName);
            Console.WriteLine("SKIP " + testName + ": private evidence is not in the public repository");
        }
        Test("UTF-8 decoder survives bytewise input", () =>
        {
            var t = new TerminalScreen("utf-8"); foreach (byte b in Encoding.UTF8.GetBytes("café ┌─┐")) t.Feed([b]);
            Check(t.Snapshot().Text[0].StartsWith("café ┌─┐"), "Incremental UTF-8 failed");
        });
        Test("Scroll margins and origin mode preserve outside rows", () =>
        {
            var t = new TerminalScreen(columns: 8, rows: 5); t.Feed(Bytes("TOP\x1b[5;1HBOTTOM\x1b[2;4r\x1b[?6h1\r\n2\r\n3\r\n4"));
            var s = t.Snapshot(); Check(s.Text[0].StartsWith("TOP") && s.Text[4].StartsWith("BOTTOM"), "Region overwrote outside rows");
            Check(s.Text[1].StartsWith("2") && s.Text[3].StartsWith("4"), "Region did not scroll");
        });
        Test("Deferred wrap, insert/delete, save cursor and device reply", () =>
        {
            var t = new TerminalScreen(columns: 4, rows: 3); t.Feed(Bytes("abcdX")); Check(t.Snapshot().Text[1].StartsWith("X"), "Autowrap broken");
            t.Feed(Bytes("\x1b[H\x1b[1@Z")); Check(t.Snapshot().Text[0] == "Zabc", "Insert failed");
            t.Feed(Bytes("\x1b[H\x1b[P")); Check(t.Snapshot().Text[0] == "abc ", "Delete failed");
            t.Feed(Bytes("\x1b[2;2H\x1b" + "7\x1b[HZ\x1b" + "8"));
            string reply = ""; t.Reply += b => reply += Encoding.ASCII.GetString(b); t.Feed(Bytes("\x1b[6n")); Check(reply == "\x1b[2;2R", "Cursor report/save failed");
        });
        Test("OSC/DCS payloads do not appear as text", () =>
        {
            var t = new TerminalScreen(); foreach (byte b in Bytes("A\x1b]0;title\aB\x1bPignored\x1b\\C")) t.Feed([b]);
            Check(t.Snapshot().Text[0].StartsWith("ABC"), "Control string leaked");
        });
        Test("Bounded backlog retains newest completed lines", () =>
        {
            var t = new TerminalScreen(backlog: 3); for (int i = 0; i < 100; i++) t.Feed(Bytes(i + "\r\n"));
            Check(t.LinesAfter().Length == 3 && t.LinesAfter()[^1].Text == "99", "Backlog not bounded");
        });
        Test("Existing profile JSON schema persists without secrets", () =>
        {
            var p = new Profiles(Path.Combine(output, "profiles")); p.Data.Characters[0].Name = "Aster"; p.Data.Characters[0].AttackPrefix = "bs"; p.Save();
            var loaded = new Profiles(p.DirectoryPath); Check(loaded.Data.Characters[0].AttackPrefix == "bs", "Profile did not roundtrip");
            string json = File.ReadAllText(Path.Combine(p.DirectoryPath, "profiles.json")); Check(json.Contains("server_id") && !json.Contains("credential_blob"), "Profile schema mismatch");
            loaded.Data.Characters[0].Palette = ["red"];
            bool rejected = false; try { loaded.Save(); } catch (ArgumentException) { rejected = true; } Check(rejected, "Invalid palette accepted");
        });
        Test("Windows credentials are scoped to server and character", () =>
        {
            var c = new CharacterProfile { ServerId = Guid.NewGuid().ToString("N") }; var other = new CharacterProfile { ServerId = c.ServerId };
            try { CredentialStore.Set(c, "temporary-fixture-secret"); Check(CredentialStore.Get(c) == "temporary-fixture-secret" && CredentialStore.Get(other) is null, "Credential scope failed"); }
            finally { CredentialStore.Forget(c); }
            Check(CredentialStore.Get(c) is null, "Credential was not removed");
        });
        await AsyncTest("Existing profiles, atlas and landmarks survive WPF migration", async () =>
        {
            string state = Path.Combine(output, "migration"); var profiles = new Profiles(state); profiles.Data.Characters[0].AttackPrefix = "bash"; profiles.Save();
            using (var oldAtlas = TinyAtlas(Path.Combine(state, "worlds", profiles.Data.Servers[0].Id + ".db"))) oldAtlas.Bookmark("My union", "1:1");
            var window = new MainWindow(state, Path.Combine(root, "server/dats/v1.11p"))
            {
                ShowInTaskbar = false,
                ShowActivated = false
            };
            window.Show();
            try
            {
                await window.Ready;
                Check(window.Atlas!.Rooms.Count == 2 && window.Atlas.Landmarks().Any(l => l.Name == "My union"), "Existing world database was replaced or missed");
                Check(window.Character.AttackPrefix == "bash", "Existing character settings lost");
            }
            finally { window.Close(); }
        });
        using var atlas = new Atlas(Path.Combine(output, "atlas.db"));
        Test("Native DAT import and generated monster names", () =>
        {
            var counts = atlas.Import(Path.Combine(root, "server/dats/v1.11p"));
            Check(counts.Rooms == 26720 && counts.Exits == 62352 && counts.Monsters == 1101, "Unexpected import counts: " + counts);
            Check(atlas.Disposition("large giant rat") == "hostile", "Generated rat name unrecognized");
            Check(atlas.Rooms["1:2140"].Name == "Newhaven, Village Entrance", "Room offset mismatch");
        });
        Test("Shortest/safest paths and landmarks", () =>
        {
            var route = atlas.Plan("1:2140", "1:2150"); Check(string.Join(',', route.Edges.Select(e => e.Command)) == "west,west,down", "Arena route incorrect");
            atlas.Bookmark("Place of Union", "1:2140"); Check(atlas.Landmarks().Any(l => l.Name == "Place of Union"), "Landmark missing");
            using var graph = TinyAtlas(Path.Combine(output, "routing.db"));
            graph.Execute("INSERT INTO rooms VALUES('1:3','Meadow','',0,'')"); graph.Execute("INSERT INTO exits VALUES('1:1','1:3','east',0,1,''); INSERT INTO exits VALUES('1:3','1:2','north',0,1,'')");
            graph.Execute("INSERT INTO rooms VALUES('1:4','Goal','',0,''); INSERT INTO exits VALUES('1:2','1:4','east',0,1,''); INSERT INTO exits VALUES('1:3','1:4','east',0,1,'')"); graph.Reload();
            Check(graph.Plan("1:1", "1:4", "safest").Edges.All(e => e.Target != "1:2"), "Safest route chose threat");
            Check(graph.Plan("1:1", "1:2", "shortest").Edges.Count == 1, "Shortest route not shortest");
            graph.SetDisposition("giant rat", "neutral"); Check(graph.Disposition("giant rat") == "neutral", "Override did not persist");
        });
        await AsyncTest("Hostile-only attacks require acknowledgement and use configured prefix", async () =>
        {
            using var graph = TinyAtlas(Path.Combine(output, "attack.db")); var s = new FakeSession(); var a = new GameAssistant(s, graph, new() { AttackPrefix = "bs" });
            s.Receive("Town\r\nAlso here: merchant, guard, Bob, giant rat.\r\nObvious exits: north\r\n[HP=40/40]:");
            a.AutoAttack = true; await a.TickAsync(100); await a.TickAsync(101);
            Check(s.Sent.SequenceEqual(new[] { "bs giant rat" }), "Wrong target or repeated attack");
            s.Receive("\r\n*Combat Engaged*\r\n[HP=40/40]:"); await a.TickAsync(102); Check(a.Observation.Combat && s.Sent.Count == 1, "Combat acknowledgement failed");
        });
        await AsyncTest("Chat, unfinished input, low health and editor suppress automation", async () =>
        {
            using var graph = TinyAtlas(Path.Combine(output, "stop.db")); var s = new FakeSession(); var a = new GameAssistant(s, graph, new());
            s.Receive("Town\r\nAlso here: merchant.\r\nObvious exits: north\r\n[HP=40/40]:"); a.AutoAttack = true; await a.TickAsync(100);
            s.Receive("\r\nBob says \"Also here: giant rat.\"\r\n[HP=40/40]:"); await a.TickAsync(101); Check(s.Sent.Count == 0, "Chat became attack target");
            s.Receive("\r\nTown\r\nAlso here: giant rat.\r\nObvious exits: north\r\n[HP=40/40]:"); a.ManualInput(); await a.TickAsync(102); Check(s.Sent.Count == 0, "Attacked during manual typing");
            a.ManualInput("status"); s.Receive("\r\n[HP=5/40]:"); await a.TickAsync(103); Check(!a.AutoAttack && s.Sent.Count == 0, "Low HP not respected");
            s.Receive("\x1b[2J\x1b[HStat:"); a.AutoAttack = true; await a.TickAsync(104); Check(!a.AutoAttack && !a.Observation.InGame, "Editor not respected");
        });
        await AsyncTest("Navigation waits for rooms, stops on timeout and manual input", async () =>
        {
            using var graph = TinyAtlas(Path.Combine(output, "travel.db")); var s = new FakeSession(); var a = new GameAssistant(s, graph, new());
            s.Receive("Town\r\nObvious exits: north\r\n[HP=40/40]:"); a.Observe(); a.BeginRoute(graph.Plan("1:1", "1:2")); await a.TickAsync(100); await a.TickAsync(101);
            Check(s.Sent.SequenceEqual(new[] { "north" }), "Unacknowledged moves repeated"); await a.TickAsync(109); Check(a.Route is null && a.Message.Contains("not confirmed"), "Timeout not handled");
            a.BeginRoute(graph.Plan("1:1", "1:2")); await a.TickAsync(110); s.Receive("\r\nForest\r\nObvious exits: none\r\n[HP=40/40]:"); await a.TickAsync(111);
            Check(a.Route is null && a.Observation.RoomId == "1:2" && a.Message == "Arrived at destination", "Arrival not confirmed");
            a.Orient("1:1"); a.BeginRoute(graph.Plan("1:1", "1:2")); a.ManualInput(); Check(a.Route is null, "Manual movement did not cancel route");
        });
        await AsyncTest("Async TCP fragmentation, password echo redaction and reconnect", async () =>
        {
            var listener = new TcpListener(IPAddress.Loopback, 0); listener.Start(); int port = ((IPEndPoint)listener.LocalEndpoint).Port;
            var server = Task.Run(async () =>
            {
                using var client = await listener.AcceptTcpClientAsync(); var stream = client.GetStream();
                await stream.WriteAsync(Encoding.ASCII.GetBytes("Password:")); byte[] line = new byte[100]; int used = 0;
                while (used < 12) used += await stream.ReadAsync(line.AsMemory(used));
                foreach (byte b in Encoding.ASCII.GetBytes("fragsecret")) { await stream.WriteAsync(new byte[] { b }); await Task.Delay(8); }
                await stream.WriteAsync(Encoding.ASCII.GetBytes("\r\nReady\r\n[HP=40]:")); await Task.Delay(300);
            });
            string capture = Path.Combine(output, "redaction");
            await using (var s = new Session(capturePath: capture))
            {
                await s.ConnectAsync(port: port); await s.WaitForAsync("Password:"); Check(s.PasswordMode, "Password mode absent");
                await s.SendLineAsync("fragsecret", true);
                for (int i = 0; i < 10; i++) { s.SaveSnapshot("partial-" + i); await Task.Delay(8); }
                await s.WaitForAsync("Ready"); s.SaveSnapshot("ready");
                Check(s.Snapshot().Text.All(l => !l.Contains("fragsecret")), "Secret leaked into snapshot");
                await s.DisconnectAsync(); await server;
                var again = listener.AcceptTcpClientAsync(); await s.ConnectAsync(port: port); using var c = await again;
                await c.GetStream().WriteAsync(Bytes("Reconnect\r\n")); await s.WaitForAsync("Reconnect"); Check(!s.Backlog().Contains("Ready"), "Reconnect retained stale screen");
            }
            listener.Stop();
            foreach (string file in Directory.GetFiles(capture)) Check(!Encoding.UTF8.GetString(File.ReadAllBytes(file)).Contains("fragsecret"), "Secret persisted in " + file);
            foreach (string line in File.ReadLines(Path.Combine(capture, "events.jsonl")))
            {
                using var entry = JsonDocument.Parse(line);
                if (entry.RootElement.TryGetProperty("base64", out var bytes))
                    Check(!Encoding.UTF8.GetString(Convert.FromBase64String(bytes.GetString()!)).Contains("fragsecret"), "Secret persisted in encoded capture event");
            }
        });
        await AsyncTest("Standalone C# JSON CLI observes async output through shared parser", async () =>
        {
            var listener = new TcpListener(IPAddress.Loopback, 0); listener.Start(); int port = ((IPEndPoint)listener.LocalEndpoint).Port;
            var host = Task.Run(async () =>
            {
                using var client = await listener.AcceptTcpClientAsync(); var stream = client.GetStream();
                await stream.WriteAsync(Bytes("Account name:\r\nObvious exits: n \borth\r\n")); await Task.Delay(1000);
            });
            string script = Path.Combine(output, "cli-script.json"), capture = Path.Combine(output, "cli-capture");
            File.WriteAllText(script, JsonSerializer.Serialize(new object[] { new { action = "connect", host = "127.0.0.1", port }, new { action = "wait", text = "Obvious exits: north" }, new { action = "screen" }, new { action = "snapshot", name = "cli" }, new { action = "disconnect" } }));
            string binary = Path.Combine(root, "client/Wayfarer.Cli/bin/Release/net9.0/Wayfarer.Cli.dll");
            Check(File.Exists(binary), "Build Wayfarer.sln before CLI verification.");
            var info = new ProcessStartInfo("dotnet") { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true };
            foreach (string arg in new[] { binary, "--capture", capture, "--script", script }) info.ArgumentList.Add(arg);
            using var process = Process.Start(info)!;
            var stdout = process.StandardOutput.ReadToEndAsync(); var stderr = process.StandardError.ReadToEndAsync();
            await process.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(15));
            string result = await stdout; Check(process.ExitCode == 0, "CLI failed: " + await stderr + result);
            Check(result.Contains("Obvious exits: north") && File.Exists(Path.Combine(capture, "cli.json")), "CLI snapshot/output missing");
            await host; listener.Stop();
        });
        Test("WPF fixed grid, palette pixel changes and PNG rendering", () =>
        {
            var t = new TerminalScreen(); t.Feed(Bytes("\x1b[32mGreen\x1b[0m ┌─┐\r\nAligned")); var s = t.Snapshot();
            var view = new TerminalView(); view.SetSnapshot(s, false); view.Measure(new Size(1500, 1000)); view.Arrange(new Rect(0, 0, view.Width, view.Height)); view.UpdateLayout();
            string before = Path.Combine(output, "palette-before.png"), after = Path.Combine(output, "palette-after.png");
            if (!TerminalView.SavePng(view, before)) throw new RenderingUnavailableException();
            var colors = Palettes.All["Wayfarer"].ToArray(); colors[2] = "#7fff00"; view.SetAppearance(colors, 16);
            view.Measure(new Size(1500, 1000)); view.Arrange(new Rect(0, 0, view.Width, view.Height)); TerminalView.SavePng(view, after);
            Check(!File.ReadAllBytes(before).SequenceEqual(File.ReadAllBytes(after)), "Palette did not change rendering");
            double width = view.Width; view.SetAppearance(colors, 18); Check(view.Width > width, "Font size did not resize cells");
            Check(t.Snapshot().Cells.Length == 25 && t.Snapshot().Cells[0].Length == 80, "Renderer reflowed grid");
        });
        File.WriteAllText(Path.Combine(output, "report.json"), JsonSerializer.Serialize(new { passed, skipped, output }, Capture.Json));
        Console.WriteLine($"{passed} checks passed, {skipped.Count} skipped. Evidence: {output}");
    }
    private static Atlas TinyAtlas(string path)
    {
        var atlas = new Atlas(path);
        atlas.Execute("INSERT INTO rooms VALUES('1:1','Town','',0,''); INSERT INTO rooms VALUES('1:2','Forest','',2,''); INSERT INTO exits VALUES('1:1','1:2','north',0,1,'');");
        atlas.Execute("INSERT INTO monsters VALUES(1,'giant rat',1,'hostile',2,6,'fixture'); INSERT INTO monsters VALUES(2,'merchant',1,'neutral',3,2,'fixture'); INSERT INTO monsters VALUES(3,'guard',1,'conditional',6,5,'fixture');");
        atlas.Reload(); return atlas;
    }
    private sealed class RenderingUnavailableException : Exception;
    private sealed class FakeSession : IGameSession
    {
        public TerminalScreen Terminal { get; } = new();
        public bool Connected { get; set; } = true;
        public bool PasswordMode => false;
        public List<string> Sent { get; } = [];
        public ScreenSnapshot Snapshot() => Terminal.Snapshot();
        public JournalLine[] LinesAfter(long sequence) => Terminal.LinesAfter(sequence);
        public string CurrentLine => Terminal.CurrentLine;
        public Task SendLineAsync(string text, bool secret = false) { Sent.Add(text); return Task.CompletedTask; }
        public void Record(string text) { }
        public void Receive(string text) => Terminal.Feed(Bytes(text));
    }
}
