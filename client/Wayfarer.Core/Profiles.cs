using System.Text.Json;
using System.Text.RegularExpressions;
using Wayfarer.Terminal;

namespace Wayfarer.Core;

public static class Palettes
{
    public static readonly Dictionary<string, string[]> All = new()
    {
        ["Wayfarer"] = ["#11181e", "#d96669", "#79b88a", "#d5b574", "#729bd6", "#b391ce", "#67bcb8", "#cbd5df", "#697986", "#ff8990", "#a7dda0", "#f4d58a", "#a4c6ff", "#dcaff5", "#96e6df", "#f2f4f8"],
        ["Classic DOS"] = ["#000000", "#aa0000", "#00aa00", "#aa5500", "#0000aa", "#aa00aa", "#00aaaa", "#aaaaaa", "#555555", "#ff5555", "#55ff55", "#ffff55", "#5555ff", "#ff55ff", "#55ffff", "#ffffff"],
        ["Lime"] = ["#11181e", "#d96669", "#7fff00", "#d5b574", "#729bd6", "#b391ce", "#67bcb8", "#cbd5df", "#697986", "#ff8990", "#ccff88", "#f4d58a", "#a4c6ff", "#dcaff5", "#96e6df", "#f2f4f8"]
    };
}
public sealed class ServerProfile
{
    public string Id { get; set; } = Guid.NewGuid().ToString("N");
    public string Name { get; set; } = "Local MajorMUD";
    public string Host { get; set; } = "127.0.0.1";
    public int Port { get; set; } = 2323;
    public string Encoding { get; set; } = "cp437";
    public string AccountPrompt { get; set; } = "Account name:";
    public string PasswordPrompt { get; set; } = "Password:";
    public string CharacterPrompt { get; set; } = "";
    public override string ToString() => Name;
}
public sealed class CharacterProfile
{
    public string Id { get; set; } = Guid.NewGuid().ToString("N");
    public string ServerId { get; set; } = "";
    public string Name { get; set; } = "Adventurer";
    public string Account { get; set; } = "";
    public string CharacterReply { get; set; } = "";
    public string AttackPrefix { get; set; } = "a";
    public string[] Palette { get; set; } = Palettes.All["Wayfarer"].ToArray();
    public int FontSize { get; set; } = 16;
    public double AttackInterval { get; set; } = 2;
    public int LowHpPercent { get; set; } = 30;
    public override string ToString() => Name;
}
public sealed class ProfileData
{
    public int Version { get; set; } = 1;
    public List<ServerProfile> Servers { get; set; } = [];
    public List<CharacterProfile> Characters { get; set; } = [];
}
public sealed class Profiles
{
    public string DirectoryPath { get; }
    public ProfileData Data { get; }
    private string FilePath => Path.Combine(DirectoryPath, "profiles.json");
    public Profiles(string path)
    {
        DirectoryPath = Path.GetFullPath(path); Directory.CreateDirectory(path);
        if (File.Exists(FilePath)) Data = JsonSerializer.Deserialize<ProfileData>(File.ReadAllText(FilePath), Capture.Json) ?? throw new InvalidDataException("Empty profiles file.");
        else
        {
            var reconstructed = new ServerProfile { Name = "Reconstructed MajorMUD - localhost" };
            Data = new()
            {
                Servers = [reconstructed],
                Characters = [
                    new() { ServerId = reconstructed.Id, Name = "Reconstructed localhost" }
                ]
            };
            Save();
        }
        Validate();
    }
    public ServerProfile Server(CharacterProfile character) => Data.Servers.Single(s => s.Id == character.ServerId);
    public void Validate() => Validate(Data);
    public static void Validate(ProfileData data)
    {
        if (data.Servers.Count == 0 || data.Characters.Count == 0) throw new ArgumentException("Create at least one server and character profile.");
        var ids = new HashSet<string>();
        foreach (var server in data.Servers)
        {
            if (!Regex.IsMatch(server.Id, "^[A-Za-z0-9_-]+$") || !ids.Add(server.Id)) throw new ArgumentException("Invalid or duplicate server ID.");
            if (string.IsNullOrWhiteSpace(server.Host) || server.Port is < 1 or > 65535) throw new ArgumentException("Enter a host and port from 1 to 65535.");
            _ = TerminalScreen.GetEncoding(server.Encoding);
        }
        var characters = new HashSet<string>();
        foreach (var c in data.Characters)
        {
            if (!ids.Contains(c.ServerId) || !characters.Add(c.Id)) throw new ArgumentException("Each character needs a unique ID and an existing server.");
            if (!Regex.IsMatch(c.AttackPrefix.Trim(), "^[A-Za-z][A-Za-z0-9 ]{0,23}$")) throw new ArgumentException("Use an attack command such as a, bs, aa, or bash.");
            if (c.Palette.Length != 16 || c.Palette.Any(p => !Regex.IsMatch(p, "^#[0-9a-fA-F]{6}$"))) throw new ArgumentException("A palette needs 16 RGB colors.");
            if (c.FontSize is < 10 or > 28 || c.AttackInterval is < .5 or > 60 || c.LowHpPercent is < 0 or > 100) throw new ArgumentException("Font: 10–28; attack interval: 0.5–60 seconds; health: 0–100%.");
        }
    }
    public void Save()
    {
        Validate(); string temp = FilePath + ".tmp";
        File.WriteAllText(temp, JsonSerializer.Serialize(Data, Capture.Json)); File.Move(temp, FilePath, true);
    }
}
