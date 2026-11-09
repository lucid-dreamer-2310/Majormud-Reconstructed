using System.IO;
using Wayfarer.Core;

namespace Wayfarer.Verify;

public static class RoomTileVerification
{
    public static void Topology(string output)
    {
        using var atlas = new Atlas(Path.Combine(output, "tile-topology.db"));
        foreach (string id in new[] { "1:1", "1:2", "1:3", "1:4", "1:5", "1:6", "1:7", "2:1" })
            atlas.Execute("INSERT INTO rooms VALUES($0,$1,'',0,'')", id, "Room " + id);
        void Edge(string from, string to, string direction, int enabled = 1) =>
            atlas.Execute("INSERT INTO exits VALUES($0,$1,$2,0,$3,'')", from, to, direction, enabled);
        Edge("1:1", "1:2", "north"); Edge("1:2", "1:1", "south");
        Edge("1:1", "1:3", "east", 0); Edge("1:3", "1:1", "west");
        Edge("1:2", "1:4", "east"); Edge("1:4", "1:2", "west");
        Edge("1:3", "1:5", "north"); Edge("1:5", "1:3", "south");
        Edge("1:1", "2:1", "south"); Edge("2:1", "1:1", "north");
        Edge("1:1", "1:6", "west"); Edge("1:1", "1:7", "up");
        atlas.Reload();
        var map = atlas.GenerateRoomTiles("1:1", 4);
        UnitTests.Check(map.Tiles.Count == 4, "Collision or non-grid exit overwrote/placed a room");
        UnitTests.Check(map.Tiles.Select(t => (t.X, t.Y)).Distinct().Count() == 4, "Tiles share a cell");
        UnitTests.Check(map.Tiles.Single(t => t.RoomId == "1:2") is { X: 0, Y: -1 }, "North coordinate differs");
        UnitTests.Check(map.Tiles.Single(t => t.RoomId == "1:3") is { X: 1, Y: 0 }, "Disabled compass edge lost geometry");
        UnitTests.Check(map.Unplaced.Any(e => e.Target is "1:4" or "1:5") &&
            new[] { "2:1", "1:6", "1:7" }.All(id => map.Unplaced.Any(e => e.Target == id)),
            "Collision, cross-map, one-way or vertical connection disappeared");
        UnitTests.Check(atlas.GenerateRoomTiles("1:1", 1).Tiles.Count == 3, "Radius crossed two edges");
    }

    public static void Appearance(string root, string output)
    {
        string path = Path.Combine(output, "tile-appearance.db");
        using (var atlas = new Atlas(path))
        {
            atlas.Import(Path.Combine(root, "server", "dats", "v1.11p"));
            atlas.SetAppearance("1:2140", new("street", "cobblestone", "wood", "gate", "test", "suggestion"));
            atlas.Import(Path.Combine(root, "server", "dats", "v1.11p"));
            UnitTests.Check(atlas.Appearance("1:2140") is { Floor: "cobblestone", Source: "manual" },
                "Source import lost manual appearance");
            UnitTests.Check(atlas.VisualSource("1:2140") is { AnsiMapFile.Length: > 0 }, "Imported visual source missing");
        }
        using var reopened = new Atlas(path);
        UnitTests.Check(reopened.Appearance("1:2140").Notes == "test", "Appearance did not persist");
        reopened.ClearAppearance("1:2140");
        UnitTests.Check(reopened.Appearance("1:2140").Source != "manual", "Clear retained manual appearance");
    }
}
