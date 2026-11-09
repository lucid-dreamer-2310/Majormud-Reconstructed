using System.Text.Json;
using Wayfarer.Core;

string? Value(string name) { int at = Array.IndexOf(args, name); return at >= 0 && at + 1 < args.Length ? args[at + 1] : null; }
if (args.Contains("--help"))
{
    Console.WriteLine("Wayfarer.Cli [--capture new-directory] [--encoding cp437] [--script script.json]\nJSON-lines actions: connect, send, text, key, wait, screen, backlog, snapshot, sleep, disconnect."); return;
}
await using var session = new Session(Value("--encoding") ?? "cp437", Value("--capture"));
Mark? mark = null;
async Task<object?> Execute(JsonElement op)
{
    string S(string key, string fallback = "") => op.TryGetProperty(key, out var v) ? v.GetString() ?? fallback : fallback;
    double N(string key, double fallback) => op.TryGetProperty(key, out var v) ? v.GetDouble() : fallback;
    bool secret = op.TryGetProperty("secret", out var flag) && flag.GetBoolean();
    string text = S("text");
    if (op.TryGetProperty("secret_env", out var env)) { text = Environment.GetEnvironmentVariable(env.GetString()!) ?? throw new ArgumentException("Missing secret environment variable."); secret = true; }
    switch (S("action"))
    {
        case "connect": await session.ConnectAsync(S("host", "127.0.0.1"), (int)N("port", 2323)); mark = null; break;
        case "send": mark = session.Mark(); await session.SendLineAsync(text, secret); break;
        case "text": mark = session.Mark(); await session.SendTextAsync(text, secret); break;
        case "key": mark = session.Mark(); await session.SendKeyAsync(S("key")); break;
        case "wait": return await session.WaitForAsync(S("text"), N("timeout", 10), mark);
        case "screen": return session.Snapshot();
        case "backlog": return session.Backlog();
        case "snapshot": session.SaveSnapshot(S("name", "screen")); break;
        case "sleep": await Task.Delay(TimeSpan.FromSeconds(Math.Clamp(N("seconds", 0), 0, 30))); break;
        case "disconnect": await session.DisconnectAsync(); break;
        default: throw new ArgumentException("Unknown action.");
    }
    return new { ok = true };
}
async Task Run(JsonElement op)
{
    try { Console.WriteLine(JsonSerializer.Serialize(await Execute(op), new JsonSerializerOptions { PropertyNamingPolicy = JsonNamingPolicy.SnakeCaseLower })); }
    catch (Exception e) { Console.WriteLine(JsonSerializer.Serialize(new { error = e.Message })); Environment.ExitCode = 1; }
}
if (Value("--script") is string script)
{
    using var document = JsonDocument.Parse(await File.ReadAllTextAsync(script));
    foreach (var op in document.RootElement.EnumerateArray()) { await Run(op); if (Environment.ExitCode != 0) break; }
}
else
{
    string? line;
    while ((line = await Console.In.ReadLineAsync()) is not null)
    { try { using var doc = JsonDocument.Parse(line); await Run(doc.RootElement); } catch (JsonException e) { Console.WriteLine(JsonSerializer.Serialize(new { error = e.Message })); Environment.ExitCode = 1; } }
}
