using System.Diagnostics;
using System.Text.Json;
using System.Text.RegularExpressions;
using Wayfarer.Terminal;

namespace Wayfarer.Core;

public sealed class Capture : IDisposable
{
    public static readonly JsonSerializerOptions Json = new() { PropertyNamingPolicy = JsonNamingPolicy.SnakeCaseLower, WriteIndented = true };
    private readonly object sync = new();
    private readonly StreamWriter events;
    private readonly FileStream received;
    private readonly Stopwatch clock = Stopwatch.StartNew();
    public string DirectoryPath { get; }
    public Capture(string path)
    {
        if (Directory.Exists(path)) throw new IOException("Capture directory must be new.");
        DirectoryPath = Path.GetFullPath(path); Directory.CreateDirectory(path);
        events = new(new FileStream(Path.Combine(path, "events.jsonl"), FileMode.CreateNew, FileAccess.Write, FileShare.Read));
        received = new(Path.Combine(path, "received.bin"), FileMode.CreateNew, FileAccess.Write, FileShare.Read);
    }
    public void Record(string direction, byte[]? data = null, bool secret = false, string? note = null)
    {
        lock (sync)
        {
            var row = new Dictionary<string, object> { ["utc"] = DateTimeOffset.UtcNow, ["elapsed"] = clock.Elapsed.TotalSeconds, ["direction"] = direction };
            if (note is not null) row["note"] = note;
            else if (secret) row["redacted"] = true;
            else
            {
                row["base64"] = Convert.ToBase64String(data ?? []);
                if (direction == "receive") { received.Write(data ?? []); received.Flush(); }
            }
            events.WriteLine(JsonSerializer.Serialize(row)); events.Flush();
        }
    }
    public void Snapshot(string name, ScreenSnapshot screen, string backlog)
    {
        if (!Regex.IsMatch(name, "^[a-zA-Z0-9_-]+$")) throw new ArgumentException("Use letters, digits, '-' or '_' for snapshot names.");
        lock (sync)
        {
            File.WriteAllText(Path.Combine(DirectoryPath, name + ".json"), JsonSerializer.Serialize(screen, Json));
            File.WriteAllText(Path.Combine(DirectoryPath, name + ".txt"), string.Join('\n', screen.Text));
            File.WriteAllText(Path.Combine(DirectoryPath, "backlog.txt"), backlog);
        }
    }
    public void Dispose() { lock (sync) { events.Dispose(); received.Dispose(); } }
}
