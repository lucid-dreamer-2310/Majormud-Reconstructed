using System.Net.Sockets;
using System.Text;
using System.Text.RegularExpressions;
using Wayfarer.Terminal;

namespace Wayfarer.Core;

public readonly record struct Mark(long Sequence, long Revision);
public interface IGameSession
{
    bool Connected { get; }
    bool PasswordMode { get; }
    ScreenSnapshot Snapshot();
    JournalLine[] LinesAfter(long sequence);
    string CurrentLine { get; }
    Task SendLineAsync(string text, bool secret = false);
    void Record(string text);
}

/// <summary>Async TCP/Telnet session used by the WPF desktop, CLI and verification runner.</summary>
public sealed class Session : IGameSession, IAsyncDisposable
{
    private readonly object sync = new();
    private readonly SemaphoreSlim sendGate = new(1);
    private readonly Encoding encoding;
    private readonly string encodingName;
    private readonly string passwordPrompt;
    private TcpClient? client;
    private CancellationTokenSource? cancellation;
    private Task? receiver;
    private TerminalScreen terminal;
    private TelnetParser telnet = new();
    private readonly List<byte[]> replies = [];
    private readonly List<string> secrets = [];
    private string secretBuffer = "";
    private bool secretSent;
    private long secretSequence;
    public Capture? Capture { get; }
    public string State { get; private set; } = "Disconnected";
    public string Error { get; private set; } = "";
    public bool Connected { get { lock (sync) return State == "Connected"; } }
    public bool PasswordMode { get; private set; }
    public string CurrentLine { get { lock (sync) return PasswordMode ? "[sensitive input]" : Redact(terminal.CurrentLine); } }
    public Session(string encoding = "cp437", string? capturePath = null, string passwordPrompt = "Password:")
    {
        encodingName = encoding; this.encoding = TerminalScreen.GetEncoding(encoding); this.passwordPrompt = passwordPrompt;
        terminal = NewTerminal(); Capture = capturePath is null ? null : new(capturePath);
    }
    private TerminalScreen NewTerminal()
    {
        var screen = new TerminalScreen(encodingName); screen.Reply += data => replies.Add(data); return screen;
    }
    public async Task ConnectAsync(string host = "127.0.0.1", int port = 2323)
    {
        await DisconnectAsync().ConfigureAwait(false);
        var connection = new TcpClient { NoDelay = true };
        var cancel = new CancellationTokenSource();
        lock (sync)
        {
            client = connection; cancellation = cancel; terminal = NewTerminal(); telnet = new(); replies.Clear();
            secretBuffer = ""; PasswordMode = secretSent = false; Error = ""; State = "Connecting";
        }
        try
        {
            await connection.ConnectAsync(host, port, cancel.Token).AsTask().WaitAsync(TimeSpan.FromSeconds(8), cancel.Token).ConfigureAwait(false);
            lock (sync)
            {
                if (client != connection) throw new OperationCanceledException();
                State = "Connected"; Capture?.Record("event", note: $"Connected to {host}:{port}; encoding={encodingName}");
                receiver = Task.Run(() => ReceiveAsync(connection, cancel.Token));
            }
        }
        catch (Exception e)
        {
            connection.Dispose();
            lock (sync) if (client == connection) { client = null; State = "Disconnected"; Error = e.Message; }
            throw;
        }
    }
    private async Task ReceiveAsync(TcpClient connection, CancellationToken token)
    {
        byte[] buffer = new byte[65536];
        try
        {
            var stream = connection.GetStream();
            while (!token.IsCancellationRequested)
            {
                int count = await stream.ReadAsync(buffer, token).ConfigureAwait(false);
                if (count == 0) break;
                List<byte[]> pending;
                lock (sync)
                {
                    if (client != connection) break;
                    Capture?.Record("receive", buffer[..count], PasswordMode);
                    var parsed = telnet.Feed(buffer.AsSpan(0, count));
                    if (parsed.Data.Length != 0)
                    {
                        terminal.Feed(parsed.Data);
                        string current = terminal.CurrentLine.TrimEnd();
                        if (Regex.IsMatch(current, @"(?:password|passphrase)\s*:\s*$", RegexOptions.IgnoreCase) ||
                            (!string.IsNullOrWhiteSpace(passwordPrompt) && current.EndsWith(passwordPrompt, StringComparison.OrdinalIgnoreCase)))
                        { PasswordMode = true; secretSequence = terminal.Sequence; }
                        else if (secretSent)
                        {
                            string response = terminal.TextSince(secretSequence);
                            foreach (string prompt in new[] { passwordPrompt, "Password:", "Passphrase:" }.Where(p => p.Length > 0))
                                response = response.Replace(prompt, "", StringComparison.OrdinalIgnoreCase);
                            response = Redact(response).Replace("[redacted]", "").Trim();
                            if (response.Length > 0 && !secrets.Any(s => s.StartsWith(response, StringComparison.OrdinalIgnoreCase)))
                                PasswordMode = secretSent = false;
                        }
                    }
                    pending = replies.ToList(); replies.Clear();
                    if (parsed.Reply.Length > 0) pending.Insert(0, parsed.Reply);
                }
                foreach (byte[] reply in pending) await SendWireAsync(reply, protocol: true, expected: connection).ConfigureAwait(false);
            }
        }
        catch (Exception e) when (e is IOException or SocketException or ObjectDisposedException or OperationCanceledException or InvalidOperationException)
        { lock (sync) if (client == connection && !token.IsCancellationRequested) Error = e.Message; }
        finally
        {
            lock (sync) if (client == connection) { client = null; State = "Disconnected"; }
            connection.Dispose();
        }
    }
    private async Task SendWireAsync(byte[] wire, bool secret = false, bool protocol = false, TcpClient? expected = null)
    {
        await sendGate.WaitAsync().ConfigureAwait(false);
        try
        {
            NetworkStream stream; CancellationToken token;
            lock (sync)
            {
                if (client is null || State != "Connected" || (expected is not null && client != expected)) throw new IOException("Not connected.");
                stream = client.GetStream(); token = cancellation!.Token;
                Capture?.Record(protocol ? "protocol" : "send", wire, secret);
            }
            await stream.WriteAsync(wire, token).ConfigureAwait(false);
        }
        finally { sendGate.Release(); }
    }
    public Task SendTextAsync(string text, bool secret = false)
    {
        byte[] data = encoding.GetBytes(text); bool sensitive;
        lock (sync)
        {
            sensitive = secret || PasswordMode;
            if (sensitive) { PasswordMode = true; secretBuffer += text; }
        }
        return SendWireAsync(TelnetParser.Escape(data), sensitive);
    }
    public Task SendLineAsync(string text, bool secret = false)
    {
        if (text.IndexOfAny(['\r', '\n', '\0']) >= 0) throw new ArgumentException("Send one line at a time.");
        byte[] data = encoding.GetBytes(text + "\r\n"); bool sensitive;
        lock (sync)
        {
            sensitive = secret || PasswordMode;
            if (sensitive)
            {
                PasswordMode = secretSent = true; secretSequence = terminal.Sequence;
                if (text.Length > 0) secrets.Add(text); secretBuffer = "";
            }
        }
        return SendWireAsync(TelnetParser.Escape(data), sensitive);
    }
    public Task SendKeyAsync(string key)
    {
        string text = key.ToLowerInvariant() switch
        {
            "enter" => "\r\n", "backspace" => "\b", "tab" => "\t", "space" => " ", "escape" => "\x1b", "delete" => "\x7f",
            "up" => "\x1b[A", "down" => "\x1b[B", "right" => "\x1b[C", "left" => "\x1b[D", "home" => "\x1b[H", "end" => "\x1b[F",
            _ => throw new ArgumentException("Unknown key: " + key)
        };
        bool sensitive;
        lock (sync)
        {
            sensitive = PasswordMode;
            if (sensitive && key == "enter")
            { secretSent = true; secretSequence = terminal.Sequence; if (secretBuffer.Length > 0) secrets.Add(secretBuffer); secretBuffer = ""; }
            else if (sensitive && key == "backspace" && secretBuffer.Length > 0) secretBuffer = secretBuffer[..^1];
        }
        return SendWireAsync(Encoding.ASCII.GetBytes(text), sensitive);
    }
    public Mark Mark() { lock (sync) return new(terminal.Sequence, terminal.Revision); }
    public async Task<string> WaitForAsync(string text, double timeout = 10, Mark? after = null, CancellationToken cancellationToken = default)
    {
        var clock = System.Diagnostics.Stopwatch.StartNew();
        while (true)
        {
            lock (sync)
            {
                string content = terminal.TextSince(after?.Sequence ?? 0);
                if (terminal.Revision > (after?.Revision ?? -1) && content.Contains(text, StringComparison.Ordinal)) return Redact(content);
                if (State == "Disconnected") throw new IOException(Error.Length > 0 ? Error : $"Disconnected waiting for '{text}'.");
            }
            if (clock.Elapsed.TotalSeconds >= timeout) throw new TimeoutException($"Timed out waiting for '{text}'.");
            await Task.Delay(20, cancellationToken).ConfigureAwait(false);
        }
    }
    private string Redact(string text)
    {
        foreach (string secret in secrets.Append(secretBuffer).Where(s => s.Length > 0).OrderByDescending(s => s.Length)) text = text.Replace(secret, "[redacted]", StringComparison.Ordinal);
        return text;
    }
    public ScreenSnapshot Snapshot()
    {
        lock (sync)
        {
            var screen = terminal.Snapshot(); string joined = string.Concat(screen.Text);
            foreach (string secret in secrets.Append(secretBuffer).Where(s => s.Length > 0))
            {
                int start = joined.IndexOf(secret, StringComparison.Ordinal);
                while (start >= 0)
                {
                    for (int i = start; i < start + secret.Length; i++) screen.Cells[i / screen.Columns][i % screen.Columns] = screen.Cells[i / screen.Columns][i % screen.Columns] with { Text = "*" };
                    start = joined.IndexOf(secret, start + secret.Length, StringComparison.Ordinal);
                }
            }
            if (PasswordMode)
            {
                // Hide incomplete remote echoes, including a password split across TCP reads.
                for (int row = 0; row < screen.Rows; row++)
                {
                    int prompt = screen.Text[row].LastIndexOf(passwordPrompt, StringComparison.OrdinalIgnoreCase);
                    if (prompt >= 0 && passwordPrompt.Length > 0)
                        for (int col = prompt + passwordPrompt.Length; col < screen.Columns; col++) screen.Cells[row][col] = screen.Cells[row][col] with { Text = " " };
                }
                for (int col = 0; col < screen.Columns; col++)
                    if (!screen.Text[screen.CursorY].Contains(passwordPrompt, StringComparison.OrdinalIgnoreCase))
                        screen.Cells[screen.CursorY][col] = screen.Cells[screen.CursorY][col] with { Text = " " };
            }
            return screen with { Text = screen.Cells.Select(r => string.Concat(r.Select(c => c.Text))).ToArray() };
        }
    }
    public JournalLine[] LinesAfter(long sequence)
    {
        lock (sync) return terminal.LinesAfter(sequence).Where(l => !PasswordMode || l.Sequence <= secretSequence).Select(l => l with { Text = Redact(l.Text) }).ToArray();
    }
    public string Backlog() { lock (sync) return string.Join('\n', LinesAfter(0).Select(l => l.Text).Append(CurrentLine)); }
    public void SaveSnapshot(string name) => (Capture ?? throw new InvalidOperationException("No capture directory.")).Snapshot(name, Snapshot(), Backlog());
    public void Record(string text) => Capture?.Record("assistant", note: text);
    public async Task DisconnectAsync()
    {
        Task? worker; CancellationTokenSource? cancel;
        lock (sync)
        {
            cancel = cancellation; cancellation = null; worker = receiver; receiver = null;
            cancel?.Cancel(); client?.Dispose(); client = null; State = "Disconnected";
        }
        if (worker is not null) await worker.ConfigureAwait(false);
        cancel?.Dispose();
    }
    public async ValueTask DisposeAsync()
    {
        await DisconnectAsync().ConfigureAwait(false);
        if (Capture is not null) { SaveSnapshot("last-screen"); Capture.Dispose(); }
    }
}
