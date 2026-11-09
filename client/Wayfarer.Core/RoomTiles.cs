namespace Wayfarer.Core;

// Visual metadata is client-owned. It does not alter the DAT records or game rules.
public sealed record RoomAppearance(string Terrain, string Floor, string Walls,
    string Feature, string Notes, string Source);
public sealed record RoomTile(string RoomId, string Name, int X, int Y,
    RoomAppearance Appearance);
public sealed record UnplacedExit(string Source, string Target, string Direction,
    string Reason);
public sealed record PlacedExit(string Source, string Target, string Direction,
    bool Enabled);
public sealed record RoomTileMap(string Center, IReadOnlyList<RoomTile> Tiles,
    IReadOnlyList<PlacedExit> Placed, IReadOnlyList<UnplacedExit> Unplaced);
public sealed record RoomVisualSource(string AnsiMapFile, int RoomType, int Light);

public sealed partial class Atlas
{
    private readonly Dictionary<string, RoomAppearance> appearances = [];
    private readonly Dictionary<string, RoomVisualSource> visualSources = [];

    private void ReloadVisualSources()
    {
        visualSources.Clear();
        foreach (var row in Query("SELECT room_id,ansi_map_file,room_type,light FROM room_visual_sources"))
            visualSources[row.GetString(0)] = new(row.GetString(1), row.GetInt32(2), row.GetInt32(3));
    }

    public RoomVisualSource? VisualSource(string roomId) => visualSources.GetValueOrDefault(roomId);

    private void ReloadAppearances()
    {
        appearances.Clear();
        foreach (var row in Query("SELECT room_id,terrain,floor,walls,feature,notes FROM room_appearances"))
            appearances[row.GetString(0)] = new(row.GetString(1), row.GetString(2),
                row.GetString(3), row.GetString(4), row.GetString(5), "manual");
    }

    public RoomAppearance Appearance(string roomId)
    {
        if (!Rooms.TryGetValue(roomId, out var room))
            throw new ArgumentException("Choose a known room.", nameof(roomId));
        if (appearances.TryGetValue(roomId, out var manual)) return manual;

        // These keywords only choose a visual starting point. They do not
        // establish a terrain, traversal, lighting, or combat rule.
        string name = room.Name.ToLowerInvariant();
        string terrain = name switch
        {
            _ when Has(name, "sewer", "drain") => "sewer",
            _ when Has(name, "crypt", "tomb", "graveyard") => "crypt",
            _ when Has(name, "cave", "cavern", "grotto") => "cave",
            _ when Has(name, "forest", "woods", "grove") => "forest",
            _ when Has(name, "river", "lake", "sea", "shore", "dock", "pier") => "waterfront",
            _ when Has(name, "desert", "dune", "sand") => "desert",
            _ when Has(name, "mountain", "cliff", "peak") => "mountain",
            _ when Has(name, "dungeon") => "dungeon",
            _ when Has(name, "arena", "coliseum") => "arena",
            _ when Has(name, "path", "trail") => "trail",
            _ when Has(name, "street", "road", "lane", "square", "plaza", "village", "city", "town") => "street",
            _ when Has(name, "tavern", "inn", "shop", "store", "bank", "temple", "hall", "house", "guild", "healer") => "interior",
            _ => "unknown"
        };
        return new(terrain, "", "", "", "", terrain == "unknown" ? "unset" : "suggested from title");
    }

    private static bool Has(string value, params string[] terms) =>
        terms.Any(term => value.Contains(term, StringComparison.Ordinal));

    public void SetAppearance(string roomId, RoomAppearance appearance)
    {
        if (!Rooms.ContainsKey(roomId)) throw new ArgumentException("Choose a known room.", nameof(roomId));
        string terrain = appearance.Terrain.Trim();
        if (terrain.Length is < 1 or > 40 ||
            appearance.Floor.Length > 80 || appearance.Walls.Length > 80 ||
            appearance.Feature.Length > 80 || appearance.Notes.Length > 1000)
            throw new ArgumentException("Room appearance field exceeds its limit.", nameof(appearance));
        var manual = appearance with { Terrain = terrain, Source = "manual" };
        Execute("INSERT OR REPLACE INTO room_appearances VALUES($0,$1,$2,$3,$4,$5)",
            roomId, manual.Terrain.Trim(), manual.Floor.Trim(), manual.Walls.Trim(),
            manual.Feature.Trim(), manual.Notes.Trim());
        appearances[roomId] = manual;
    }

    public void ClearAppearance(string roomId)
    {
        Execute("DELETE FROM room_appearances WHERE room_id=$0", roomId);
        appearances.Remove(roomId);
    }

    private static readonly (int X, int Y)[] Plane =
        [(0, -1), (0, 1), (1, 0), (-1, 0), (1, -1), (-1, -1), (1, 1), (-1, 1)];
    private static readonly int[] Opposite = [1, 0, 3, 2, 7, 6, 5, 4];

    /// <summary>
    /// Places one room per grid cell around a center. Only reciprocal,
    /// same-map compass exits are treated as geometric evidence. Non-grid
    /// connections and conflicting coordinates remain explicit unplaced exits.
    /// </summary>
    public RoomTileMap GenerateRoomTiles(string center, int radius = 5)
    {
        if (!Rooms.ContainsKey(center)) throw new ArgumentException("Choose a known room.", nameof(center));
        if (radius is < 1 or > 12) throw new ArgumentOutOfRangeException(nameof(radius));
        var positions = new Dictionary<string, (int X, int Y)> { [center] = (0, 0) };
        var occupied = new Dictionary<(int X, int Y), string> { [(0, 0)] = center };
        var queue = new Queue<(string Id, int Steps)>();
        var unplaced = new List<UnplacedExit>();
        queue.Enqueue((center, 0));
        string map = center.Split(':', 2)[0];
        while (queue.Count > 0)
        {
            var (id, steps) = queue.Dequeue();
            if (steps >= radius) continue;
            var origin = positions[id];
            foreach (var edge in Exits(id))
            {
                int direction = Array.IndexOf(Directions, edge.Command);
                if (direction < 0 || direction >= Plane.Length || edge.Kind == 8 ||
                    edge.Target.Split(':', 2)[0] != map || !Rooms.ContainsKey(edge.Target))
                {
                    unplaced.Add(new(id, edge.Target, edge.Command, "Non-grid or unknown destination"));
                    continue;
                }
                if (!Exits(edge.Target).Any(back => back.Command == Directions[Opposite[direction]] && back.Target == id))
                {
                    unplaced.Add(new(id, edge.Target, edge.Command, "No reciprocal compass exit"));
                    continue;
                }
                var next = (origin.X + Plane[direction].X, origin.Y + Plane[direction].Y);
                if (positions.TryGetValue(edge.Target, out var existing))
                {
                    if (existing != next)
                        unplaced.Add(new(id, edge.Target, edge.Command, "Conflicting coordinates"));
                    continue;
                }
                if (occupied.TryGetValue(next, out var occupant))
                {
                    if (occupant != edge.Target)
                        unplaced.Add(new(id, edge.Target, edge.Command, "Grid cell already occupied"));
                    continue;
                }
                positions[edge.Target] = next;
                occupied[next] = edge.Target;
                queue.Enqueue((edge.Target, steps + 1));
            }
        }
        var tiles = positions.Select(pair => new RoomTile(pair.Key, Rooms[pair.Key].Name,
            pair.Value.X, pair.Value.Y, Appearance(pair.Key)))
            .OrderBy(tile => tile.Y).ThenBy(tile => tile.X).ToArray();
        var placed = new List<PlacedExit>();
        foreach (var (id, origin) in positions)
            foreach (var edge in Exits(id))
            {
                int direction = Array.IndexOf(Directions, edge.Command);
                if (direction < 0 || direction >= Plane.Length ||
                    string.CompareOrdinal(id, edge.Target) >= 0 ||
                    !positions.TryGetValue(edge.Target, out var target) ||
                    target != (origin.X + Plane[direction].X, origin.Y + Plane[direction].Y)) continue;
                if (!Exits(edge.Target).Any(back =>
                    back.Command == Directions[Opposite[direction]] && back.Target == id)) continue;
                placed.Add(new(id, edge.Target, edge.Command, edge.Enabled));
            }
        return new(center, tiles, placed, unplaced);
    }
}
