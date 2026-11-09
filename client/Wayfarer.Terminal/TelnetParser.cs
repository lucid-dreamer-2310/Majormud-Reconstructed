namespace Wayfarer.Terminal;

/// <summary>Packet boundaries never affect IAC negotiation or delivered application bytes.</summary>
public sealed class TelnetParser(int columns = 80, int rows = 25)
{
    private enum State { Data, Iac, Option, Sub, SubIac }
    private State state;
    private byte command;
    private readonly List<byte> sub = [];
    private readonly HashSet<byte> remote = [], local = [];
    private readonly HashSet<(byte, byte)> refused = [];
    public static byte[] Escape(ReadOnlySpan<byte> data)
    {
        var result = new List<byte>(data.Length);
        foreach (byte b in data) { result.Add(b); if (b == 255) result.Add(b); }
        return result.ToArray();
    }
    public (byte[] Data, byte[] Reply) Feed(ReadOnlySpan<byte> wire)
    {
        List<byte> text = [], replies = [];
        foreach (byte b in wire)
        {
            switch (state)
            {
                case State.Data: if (b == 255) state = State.Iac; else text.Add(b); break;
                case State.Iac:
                    if (b == 255) { text.Add(b); state = State.Data; }
                    else if (b is 251 or 252 or 253 or 254) { command = b; state = State.Option; }
                    else if (b == 250) { sub.Clear(); state = State.Sub; }
                    else state = State.Data;
                    break;
                case State.Option: Negotiate(command, b, replies); state = State.Data; break;
                case State.Sub: if (b == 255) state = State.SubIac; else if (sub.Count < 4096) sub.Add(b); break;
                case State.SubIac:
                    if (b == 240)
                    {
                        if (sub.SequenceEqual(new byte[] { 24, 1 }) && local.Contains(24)) replies.AddRange([255, 250, 24, 0, 86, 84, 49, 48, 48, 255, 240]);
                        sub.Clear(); state = State.Data;
                    }
                    else { if (b == 255 && sub.Count < 4096) sub.Add(b); state = State.Sub; }
                    break;
            }
        }
        return (text.ToArray(), replies.ToArray());
    }
    private void Negotiate(byte cmd, byte option, List<byte> result)
    {
        switch (cmd)
        {
            case 251:
                if (option is 0 or 1 or 3) { if (remote.Add(option)) result.AddRange([255, 253, option]); }
                else if (refused.Add((cmd, option))) result.AddRange([255, 254, option]);
                break;
            case 253:
                if (option is 0 or 3 or 24 or 31)
                {
                    if (local.Add(option))
                    {
                        result.AddRange([255, 251, option]);
                        if (option == 31)
                        {
                            result.AddRange([255, 250, 31]);
                            result.AddRange(Escape([(byte)(columns >> 8), (byte)columns, (byte)(rows >> 8), (byte)rows]));
                            result.AddRange([255, 240]);
                        }
                    }
                }
                else if (refused.Add((cmd, option))) result.AddRange([255, 252, option]);
                break;
            case 252: if (remote.Remove(option)) result.AddRange([255, 254, option]); refused.Remove((251, option)); break;
            case 254: if (local.Remove(option)) result.AddRange([255, 252, option]); refused.Remove((253, option)); break;
        }
    }
}
