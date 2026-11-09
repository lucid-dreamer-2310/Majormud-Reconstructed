using System.Buffers.Binary;
using System.Security.Cryptography;
using Microsoft.Data.Sqlite;
using Wayfarer.Terminal;

namespace Wayfarer.Core;

public sealed record Room(string Id, string Name, string Description, double Risk, string Reason)
{ public override string ToString() => $"{Name}\n{Id} · risk {Risk:g}"; }
public sealed record Exit(string Source, string Target, string Command, int Kind = 0, bool Enabled = true, string Reason = "");
public sealed record Route(string Start, string Destination, List<Exit> Edges, double Risk, string Policy);
public sealed record Monster(int Id, string Name, int Level, string Disposition, int Alignment, int GroupId, string Source);
public sealed record Landmark(string Name, string RoomId, string Note)
{ public override string ToString() => Name; }

/// <summary>Server-scoped atlas. Record offsets and risk policy are ported from the verified client;
/// converted DAT sources are read-only. No dependency on the reconstructed server's C++ ABI.</summary>
public sealed partial class Atlas : IDisposable
{
    public static readonly string[] Directions = ["north", "south", "east", "west", "northeast", "northwest", "southeast", "southwest", "up", "down"];
    private readonly SqliteConnection db;
    public Dictionary<string, Room> Rooms { get; private set; } = [];
    public Dictionary<string, List<string>> ByName { get; } = new(StringComparer.OrdinalIgnoreCase);
    public Dictionary<string, List<Exit>> Edges { get; } = [];
    public Dictionary<string, List<Monster>> Monsters { get; } = new(StringComparer.OrdinalIgnoreCase);
    private readonly Dictionary<string, string> overrides = new(StringComparer.OrdinalIgnoreCase);
    public IEnumerable<string> KnownNames => Monsters.Keys.Union(overrides.Keys, StringComparer.OrdinalIgnoreCase);
    public Atlas(string path)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(path))!);
        db = new(new SqliteConnectionStringBuilder { DataSource = path }.ToString()); db.Open();
        Execute("""
            CREATE TABLE IF NOT EXISTS rooms(id TEXT PRIMARY KEY, name TEXT, description TEXT, risk REAL, reason TEXT);
            CREATE TABLE IF NOT EXISTS exits(source TEXT,target TEXT,command TEXT,kind INTEGER,enabled INTEGER,reason TEXT,PRIMARY KEY(source,command));
            CREATE TABLE IF NOT EXISTS monsters(id INTEGER PRIMARY KEY,name TEXT,level INTEGER,disposition TEXT,alignment INTEGER,group_id INTEGER,source TEXT);
            CREATE TABLE IF NOT EXISTS monster_aliases(monster_id INTEGER,name TEXT,PRIMARY KEY(monster_id,name));
            CREATE TABLE IF NOT EXISTS room_monsters(room_id TEXT,monster_id INTEGER,threat REAL,PRIMARY KEY(room_id,monster_id));
            CREATE TABLE IF NOT EXISTS monster_overrides(name TEXT PRIMARY KEY,disposition TEXT,note TEXT);
            CREATE TABLE IF NOT EXISTS room_overrides(id TEXT PRIMARY KEY,risk REAL,note TEXT);
            CREATE TABLE IF NOT EXISTS room_appearances(room_id TEXT PRIMARY KEY,terrain TEXT NOT NULL,floor TEXT NOT NULL,walls TEXT NOT NULL,feature TEXT NOT NULL,notes TEXT NOT NULL);
            CREATE TABLE IF NOT EXISTS room_visual_sources(room_id TEXT PRIMARY KEY,ansi_map_file TEXT NOT NULL,room_type INTEGER NOT NULL,light INTEGER NOT NULL);
            CREATE TABLE IF NOT EXISTS landmarks(name TEXT PRIMARY KEY COLLATE NOCASE,room_id TEXT,note TEXT);
            CREATE TABLE IF NOT EXISTS metadata(key TEXT PRIMARY KEY,value TEXT);
            CREATE INDEX IF NOT EXISTS room_name ON rooms(name);
            CREATE INDEX IF NOT EXISTS monster_name ON monsters(name);
            """);
        Reload();
    }
    public void Execute(string sql, params object[] values)
    {
        using var cmd = db.CreateCommand(); cmd.CommandText = sql;
        for (int i = 0; i < values.Length; i++) cmd.Parameters.AddWithValue("$" + i, values[i]);
        cmd.ExecuteNonQuery();
    }
    private IEnumerable<SqliteDataReader> Query(string sql)
    {
        using var cmd = db.CreateCommand(); cmd.CommandText = sql;
        using var reader = cmd.ExecuteReader(); while (reader.Read()) yield return reader;
    }
    public void Reload()
    {
        Rooms.Clear(); ByName.Clear(); Edges.Clear(); Monsters.Clear(); overrides.Clear();
        foreach (var r in Query("SELECT id,name,description,risk,reason FROM rooms"))
        {
            var room = new Room(r.GetString(0), r.GetString(1), r.GetString(2), r.GetDouble(3), r.GetString(4)); Rooms.Add(room.Id, room);
            if (!ByName.TryGetValue(room.Name, out var names)) ByName[room.Name] = names = [];
            names.Add(room.Id);
        }
        foreach (var r in Query("SELECT source,target,command,kind,enabled,reason FROM exits ORDER BY source,command"))
        {
            var edge = new Exit(r.GetString(0), r.GetString(1), r.GetString(2), r.GetInt32(3), r.GetBoolean(4), r.GetString(5));
            if (!Edges.TryGetValue(edge.Source, out var list)) Edges[edge.Source] = list = [];
            list.Add(edge);
        }
        Dictionary<int, Monster> byId = [];
        void Add(string name, Monster m) { if (!Monsters.TryGetValue(name, out var list)) Monsters[name] = list = []; list.Add(m); }
        foreach (var r in Query("SELECT id,name,level,disposition,alignment,group_id,source FROM monsters"))
        {
            var m = new Monster(r.GetInt32(0), r.GetString(1), r.GetInt32(2), r.GetString(3), r.GetInt32(4), r.GetInt32(5), r.GetString(6));
            byId[m.Id] = m; Add(m.Name, m);
        }
        foreach (var r in Query("SELECT monster_id,name FROM monster_aliases"))
            if (byId.TryGetValue(r.GetInt32(0), out var m) && !m.Name.Equals(r.GetString(1), StringComparison.OrdinalIgnoreCase)) Add(r.GetString(1), m);
        foreach (var r in Query("SELECT name,disposition FROM monster_overrides")) overrides[r.GetString(0)] = r.GetString(1);
        Dictionary<string, double> risks = [];
        foreach (var r in Query("SELECT room_id,monster_id,threat FROM room_monsters"))
        {
            if (!byId.TryGetValue(r.GetInt32(1), out var m)) continue;
            string id = r.GetString(0); double risk = Disposition(m.Name) == "neutral" ? 0 : r.GetDouble(2);
            risks[id] = Math.Max(risks.GetValueOrDefault(id), risk);
        }
        foreach (var (id, risk) in risks)
            if (Rooms.TryGetValue(id, out var room)) Rooms[id] = room with { Risk = risk, Reason = $"Monster threat estimate {risk:g}; HP/10 + maximum attack damage. Live spawns may differ." };
        foreach (var r in Query("SELECT id,risk,note FROM room_overrides"))
            if (Rooms.TryGetValue(r.GetString(0), out var room)) Rooms[room.Id] = room with { Risk = r.GetDouble(1), Reason = r.GetString(2) };
        ReloadAppearances();
        ReloadVisualSources();
    }
    private static IEnumerable<byte[]> Records(string path, int size)
    {
        using var source = new SqliteConnection(new SqliteConnectionStringBuilder { DataSource = Path.GetFullPath(path), Mode = SqliteOpenMode.ReadOnly }.ToString()); source.Open();
        using var cmd = source.CreateCommand(); cmd.CommandText = "SELECT data FROM data_t ORDER BY id";
        using var reader = cmd.ExecuteReader();
        while (reader.Read())
        { var bytes = (byte[])reader[0]; if (bytes.Length != size) throw new InvalidDataException($"{path}: expected {size} bytes."); yield return bytes; }
    }
    private static int I(byte[] b, int o) => BinaryPrimitives.ReadInt32LittleEndian(b.AsSpan(o));
    private static short H(byte[] b, int o) => BinaryPrimitives.ReadInt16LittleEndian(b.AsSpan(o));
    private static ushort U(byte[] b, int o) => BinaryPrimitives.ReadUInt16LittleEndian(b.AsSpan(o));
    private static string Field(byte[] b, int o, int size)
    { int end = Array.IndexOf(b, (byte)0, o, size); return TerminalScreen.GetEncoding("cp437").GetString(b, o, end < 0 ? size : end - o).TrimEnd(); }
    private void Bulk(string sql, IEnumerable<object[]> rows, SqliteTransaction tx)
    {
        using var cmd = db.CreateCommand(); cmd.Transaction = tx; cmd.CommandText = sql;
        foreach (object[] row in rows)
        {
            if (cmd.Parameters.Count == 0) for (int i = 0; i < row.Length; i++) cmd.Parameters.AddWithValue("$" + i, row[i]);
            else for (int i = 0; i < row.Length; i++) cmd.Parameters[i].Value = row[i];
            cmd.ExecuteNonQuery();
        }
    }
    public (int Rooms, int Exits, int Monsters) Import(string directory)
    {
        Dictionary<int, string> blocks = [];
        foreach (byte[] b in Records(Path.Combine(directory, "wcctext2.db"), 2024))
        {
            if (U(b, 0) != 0) continue;
            int end = Array.IndexOf(b, (byte)0, 24); if (end < 0) end = b.Length;
            blocks[I(b, 16)] = TerminalScreen.GetEncoding("cp437").GetString(b[24..end].Select(c => unchecked((byte)(c - 32))).ToArray());
        }
        List<object[]> monsters = [], aliases = [], rooms = [], exits = [], roomMonsters = [], roomVisualSources = [];
        Dictionary<int, List<(int Index, int Id)>> groups = [];
        Dictionary<int, double> threat = [];
        Dictionary<int, string> dispositions = [];
        foreach (byte[] b in Records(Path.Combine(directory, "wccknms2.db"), 756))
        {
            int id = I(b, 0), group = H(b, 84), level = I(b, 88), index = H(b, 92), alignment = U(b, 174);
            string name = Field(b, 54, 29), disposition = group == 5 || alignment == 6 ? "conditional" : alignment is 0 or 3 or 4 ? "neutral" : alignment is 1 or 2 or 5 ? "hostile" : "unknown";
            monsters.Add([id, name, level, disposition, alignment, group, "V1.11p +0x54 group, +0xAE alignment; native aggression conditions apply"]);
            dispositions[id] = disposition;
            if (!groups.TryGetValue(group, out var members)) groups[group] = members = [];
            members.Add((index, id));
            threat[id] = Math.Round(Math.Max(1, (int)H(b, 120)) / 10.0 + Math.Max(0, Enumerable.Range(0, 5).Max(n => (int)H(b, 328 + n * 2))), 1);
            foreach (string line in blocks.GetValueOrDefault(I(b, 292), "").Split('\n').Take(1000).Select(s => s.TrimEnd('\r')))
            {
                string alias = line.StartsWith("A:") ? name + " " + line[2..] : line.StartsWith("B:") ? line[2..Math.Min(line.Length, 30)] + " " + name :
                    line.StartsWith("F:") ? line[2..] : line.StartsWith("N:") ? name : line;
                if (alias.Length > 0) aliases.Add([id, alias[..Math.Min(29, alias.Length)]]);
            }
        }
        foreach (byte[] b in Records(Path.Combine(directory, "wccmp002.db"), 1544))
        {
            int map = I(b, 0); string id = $"{map}:{I(b, 4)}", name = Field(b, 261, 53);
            string description = string.Join(' ', Enumerable.Range(0, 7).Select(n => Field(b, 314 + n * 71, 70))).Trim();
            int group = H(b, 1376), low = H(b, 1122), high = H(b, 1124), regeneration = I(b, 1372), explicitId = I(b, 1128), npc = I(b, 1480);
            var members = group == -1 ? groups.Values.SelectMany(x => x) : groups.GetValueOrDefault(group) ?? [];
            HashSet<int> candidates = members.Where(m => (low == 0 || m.Index >= low) && (high == 0 || m.Index <= high) && regeneration > 0 && high > 0).Select(m => m.Id).ToHashSet();
            if (dispositions.ContainsKey(explicitId)) candidates.Add(explicitId);
            if (dispositions.ContainsKey(npc)) candidates.Add(npc);
            foreach (int m in candidates) roomMonsters.Add([id, m, threat[m]]);
            double risk = candidates.Where(m => dispositions[m] != "neutral").Select(m => threat[m]).DefaultIfEmpty(0).Max();
            rooms.Add([id, name, description, risk, $"Monster threat estimate {risk:g}; live spawns may differ"]);
            roomVisualSources.Add([id, Field(b, 0x32b, 13), U(b, 0x43c), H(b, 0x46c)]);
            for (int n = 0; n < Directions.Length; n++)
            {
                int dest = I(b, 824 + n * 4); if (dest <= 0) continue;
                int kind = H(b, 864 + n * 2), param = I(b, 884 + n * 4), state = H(b, 924 + n * 2);
                bool enabled = kind is 0 or 8 or 17 or 18 or 19 or 21 || (kind == 2 && state == 0) || (kind == 7 && param == 0);
                exits.Add([id, $"{(kind == 8 ? param : map)}:{dest}", Directions[n], kind, enabled, enabled ? "" : $"Conditional exit type {kind}; requires manual traversal"]);
            }
        }
        using (var tx = db.BeginTransaction())
        {
            foreach (string table in new[] { "rooms", "exits", "monsters", "monster_aliases", "room_monsters", "room_visual_sources" })
            { using var cmd = db.CreateCommand(); cmd.Transaction = tx; cmd.CommandText = "DELETE FROM " + table; cmd.ExecuteNonQuery(); }
            Bulk("INSERT INTO rooms VALUES($0,$1,$2,$3,$4)", rooms, tx);
            Bulk("INSERT INTO exits VALUES($0,$1,$2,$3,$4,$5)", exits, tx);
            Bulk("INSERT INTO monsters VALUES($0,$1,$2,$3,$4,$5,$6)", monsters, tx);
            Bulk("INSERT OR IGNORE INTO monster_aliases VALUES($0,$1)", aliases, tx);
            Bulk("INSERT INTO room_monsters VALUES($0,$1,$2)", roomMonsters, tx);
            Bulk("INSERT INTO room_visual_sources VALUES($0,$1,$2,$3)", roomVisualSources, tx);
            foreach (string file in new[] { "wcctext2.db", "wccknms2.db", "wccmp002.db" })
                Bulk("INSERT OR REPLACE INTO metadata VALUES($0,$1)", [new object[] { file, Convert.ToHexStringLower(SHA256.HashData(File.ReadAllBytes(Path.Combine(directory, file)))) }], tx);
            if (rooms.Any(r => (string)r[0] == "1:2140" && (string)r[1] == "Newhaven, Village Entrance"))
                Bulk("INSERT OR IGNORE INTO landmarks VALUES($0,$1,$2)", [new object[] { "Newhaven entrance", "1:2140", "V1.11p starting room" }], tx);
            tx.Commit();
        }
        Reload(); return (rooms.Count, exits.Count, monsters.Count);
    }
    public string Disposition(string name)
    {
        name = name.Trim(); if (overrides.TryGetValue(name, out string? value)) return value;
        var values = Monsters.GetValueOrDefault(name, []).Select(m => overrides.GetValueOrDefault(m.Name, m.Disposition)).Distinct().ToArray();
        return values.Length == 1 ? values[0] : "unknown";
    }
    public void SetDisposition(string name, string disposition)
    {
        if (!new[] { "hostile", "neutral", "conditional", "unknown" }.Contains(disposition)) throw new ArgumentException("Unknown disposition.");
        Execute("INSERT OR REPLACE INTO monster_overrides VALUES($0,$1,$2)", name.ToLowerInvariant(), disposition, "User classification"); Reload();
    }
    public void SetRisk(string id, double risk, string note)
    {
        if (!Rooms.ContainsKey(id) || !double.IsFinite(risk) || risk < 0) throw new ArgumentException("Choose a known room and non-negative risk.");
        Execute("INSERT OR REPLACE INTO room_overrides VALUES($0,$1,$2)", id, risk, note); Reload();
    }
    public void Bookmark(string name, string id)
    {
        if (!Rooms.ContainsKey(id) || string.IsNullOrWhiteSpace(name)) throw new ArgumentException("Choose a known room and a landmark name.");
        Execute("INSERT OR REPLACE INTO landmarks VALUES($0,$1,$2)", name.Trim(), id, "User orientation landmark");
    }
    public Landmark[] Landmarks() => Query("SELECT name,room_id,note FROM landmarks ORDER BY name").Select(r => new Landmark(r.GetString(0), r.GetString(1), r.GetString(2))).ToArray();
    public Room[] Search(string query, int limit = 150) => Rooms.Values.Where(r => r.Name.Contains(query.Trim(), StringComparison.OrdinalIgnoreCase) || r.Id == query.Trim()).Take(limit).ToArray();
    public List<Exit> Exits(string room) => Edges.GetValueOrDefault(room, []);
    public (string? Id, List<string> Candidates) Locate(string title, IEnumerable<string> exits, string? expected)
    {
        var candidates = ByName.GetValueOrDefault(title.Trim(), []).Where(id => exits.All(d => Exits(id).Any(e => e.Command == d))).ToList();
        return (expected is not null && candidates.Contains(expected) ? expected : candidates.Count == 1 ? candidates[0] : null, candidates);
    }
    public Route Plan(string start, string destination, string policy = "balanced", double? maxRisk = null, HashSet<(string, string)>? blocked = null)
    {
        if (!Rooms.ContainsKey(start) || !Rooms.ContainsKey(destination)) throw new ArgumentException("Both endpoints must be known rooms.");
        if (!new[] { "shortest", "safest", "balanced" }.Contains(policy)) throw new ArgumentException("Unknown route policy.");
        var queue = new PriorityQueue<(string Id, double Risk, int Steps), (double, double)>(); queue.Enqueue((start, 0, 0), (0, 0));
        Dictionary<string, (double, double)> best = new() { [start] = (0, 0) }; Dictionary<string, Exit> previous = [];
        while (queue.TryDequeue(out var current, out var score))
        {
            if (score != best[current.Id]) continue;
            if (current.Id == destination)
            {
                List<Exit> steps = []; string at = destination;
                while (at != start) { var edge = previous[at]; steps.Add(edge); at = edge.Source; }
                steps.Reverse(); return new(start, destination, steps, current.Risk, policy);
            }
            foreach (var edge in Exits(current.Id))
            {
                if (!edge.Enabled || !Rooms.TryGetValue(edge.Target, out var room) || (maxRisk.HasValue && room.Risk > maxRisk) || (blocked?.Contains((edge.Source, edge.Command)) ?? false)) continue;
                double risk = current.Risk + room.Risk; int steps = current.Steps + 1;
                (double, double) cost = policy == "shortest" ? (steps, risk) : policy == "safest" ? (risk, steps) : (steps + 3 * risk, steps);
                if (best.TryGetValue(edge.Target, out var old) && cost.CompareTo(old) >= 0) continue;
                best[edge.Target] = cost; previous[edge.Target] = edge; queue.Enqueue((edge.Target, risk, steps), cost);
            }
        }
        throw new InvalidOperationException("No traversable route meets these limits; conditional exits require manual travel.");
    }
    public void Dispose() => db.Dispose();
}
