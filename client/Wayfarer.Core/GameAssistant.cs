using System.Diagnostics;
using System.Text.RegularExpressions;

namespace Wayfarer.Core;

public sealed class Observation
{
    public string? RoomId { get; set; }
    public string Title { get; set; } = "Location not yet identified";
    public List<string> Candidates { get; set; } = [];
    public List<string> Occupants { get; set; } = [];
    public List<string> Exits { get; set; } = [];
    public int? Hp { get; set; }
    public int? MaxHp { get; set; }
    public bool InGame { get; set; }
    public bool Combat { get; set; }
    public long RoomRevision { get; set; }
}

/// <summary>One owner (the desktop dispatcher) observes completed terminal lines and schedules commands.
/// An attack or move must be acknowledged before another automated action is issued.</summary>
public sealed class GameAssistant(IGameSession session, Atlas atlas, CharacterProfile character)
{
    private static readonly Dictionary<string, string> Aliases = new()
    { ["n"] = "north", ["s"] = "south", ["e"] = "east", ["w"] = "west", ["ne"] = "northeast", ["nw"] = "northwest", ["se"] = "southeast", ["sw"] = "southwest", ["u"] = "up", ["d"] = "down" };
    private readonly Stopwatch clock = Stopwatch.StartNew();
    private long sequence, lastRevision = -1;
    private string? roomTitle, expected;
    private List<string> occupants = [];
    private readonly HashSet<string> attacked = new(StringComparer.OrdinalIgnoreCase);
    private (string Name, double Deadline)? pendingTarget;
    private double nextAttack, deadline;
    private bool refreshNeeded;
    private (Exit Edge, long Revision)? awaiting;
    private int routeIndex;
    public Observation Observation { get; } = new();
    public bool AutoAttack { get; set; }
    public bool ManualBusy { get; private set; }
    public string Message { get; private set; } = "Ready — manual control";
    public Route? Route { get; private set; }
    private void Note(string text) { Message = text; session.Record(text); }
    public void Stop(string reason = "Automation stopped")
    { AutoAttack = false; Route = null; awaiting = null; expected = null; pendingTarget = null; refreshNeeded = false; Note(reason); }
    public void ManualInput(string? command = null)
    {
        ManualBusy = command is null;
        if (Route is not null) Stop("Route stopped by manual input");
        if (string.IsNullOrWhiteSpace(command)) return;
        string word = command.Trim().ToLowerInvariant(); word = Aliases.GetValueOrDefault(word, word);
        expected = Observation.RoomId is null ? null : atlas.Exits(Observation.RoomId).FirstOrDefault(e => e.Command == word)?.Target;
        if (Atlas.Directions.Contains(word)) Observation.Occupants.Clear();
    }
    private void Line(string line)
    {
        string text = Regex.Replace(line.Trim(), @"^\[HP=[^\]]+\]:\s*", "");
        if (atlas.ByName.ContainsKey(text)) { roomTitle = text; occupants = []; }
        else if (roomTitle is not null && text.StartsWith("Also here: ", StringComparison.Ordinal))
            occupants.AddRange(Regex.Split(text[11..].TrimEnd('.'), @",\s*|\s+and\s+").Select(s => s.Trim()).Where(s => s.Length > 0));
        else if (roomTitle is not null && (text.StartsWith("Obvious exits:") || text.StartsWith("Visible exits:")))
        {
            var exits = Atlas.Directions.Where(d => Regex.IsMatch(text, @"\b" + d + @"\b", RegexOptions.IgnoreCase)).ToList();
            var located = atlas.Locate(roomTitle, exits, expected); string? previous = Observation.RoomId;
            Observation.RoomId = located.Id; Observation.Candidates = located.Candidates; Observation.Title = roomTitle;
            Observation.Exits = exits; Observation.Occupants = occupants.ToList(); Observation.RoomRevision++; roomTitle = null;
            if (located.Id != previous) { attacked.Clear(); pendingTarget = null; }
            if (located.Id is null) Stop("Location is ambiguous — select a known room or landmark to orient");
        }
        if (text.Contains("*Combat Engaged*"))
        {
            Observation.Combat = true; pendingTarget = null;
            if (Route is not null) { Route = null; awaiting = null; Note("Route stopped: combat engaged"); }
        }
        if (text.Contains("You have defeated "))
        {
            Observation.Combat = false; pendingTarget = null;
            string target = text[(text.IndexOf("You have defeated ", StringComparison.Ordinal) + 18)..].TrimEnd('.', '!', ' ');
            Observation.Occupants.RemoveAll(n => n.Equals(target, StringComparison.OrdinalIgnoreCase));
            nextAttack = clock.Elapsed.TotalSeconds + character.AttackInterval;
        }
        if (text.Contains("*Combat Off*"))
        {
            Observation.Combat = false; pendingTarget = null; Observation.Occupants.Clear(); attacked.Clear();
            refreshNeeded = AutoAttack; nextAttack = clock.Elapsed.TotalSeconds + character.AttackInterval;
        }
        Match arrival = Regex.Match(text, @"^(?:A |An |The )?(.+?) (?:moves|creeps|walks|runs|shambles|flies|slithers) into the room(?: from .+)?\.$");
        if (arrival.Success && atlas.Disposition(arrival.Groups[1].Value) != "unknown")
        {
            string name = arrival.Groups[1].Value;
            if (!Observation.Occupants.Contains(name)) { Observation.Occupants.Add(name); attacked.Remove(name); }
        }
        string lower = text.ToLowerInvariant();
        if (new[] { "you have died", "you are dead", "goodbye.", "account name:" }.Any(lower.Contains))
        { Observation.InGame = false; if (AutoAttack || Route is not null) Stop("Automation stopped: left active gameplay"); }
        if (pendingTarget.HasValue && new[] { "not here", "don't see", "cannot", "can't", "not allowed", "unknown command", "unable", "not enough" }.Any(lower.Contains))
            Stop("Attack rejected by server; check command and target");
        Match hp = Regex.Match(text, @"(?:Hits|Hit Points|HP)\s*:\s*(\d+)\s*/\s*(\d+)", RegexOptions.IgnoreCase);
        if (hp.Success) { Observation.Hp = int.Parse(hp.Groups[1].Value); Observation.MaxHp = int.Parse(hp.Groups[2].Value); }
    }
    public void Observe()
    {
        var snapshot = session.Snapshot(); if (snapshot.Revision == lastRevision) return;
        lastRevision = snapshot.Revision;
        foreach (var line in session.LinesAfter(sequence)) { Line(line.Text); sequence = line.Sequence; }
        string current = session.CurrentLine;
        Match prompt = Regex.Match(current, @"\[HP=(\d+)(?:/(\d+))?[^\]]*\]");
        if (prompt.Success)
        { Observation.InGame = true; Observation.Hp = int.Parse(prompt.Groups[1].Value); if (prompt.Groups[2].Success) Observation.MaxHp = int.Parse(prompt.Groups[2].Value); }
        if (current.Trim() == "Stat:" || current.Contains("Character Creation"))
        { Observation.InGame = false; if (AutoAttack || Route is not null) Stop("Character editor active — automation stopped"); }
    }
    public void Orient(string id)
    {
        if (!atlas.Rooms.TryGetValue(id, out var room)) throw new ArgumentException("Unknown room.");
        if (Route is not null) Stop("Route stopped for orientation");
        Observation.RoomId = id; Observation.Title = room.Name; Observation.Candidates = [id]; expected = id;
        Note($"Oriented at {room.Name} [{id}]");
    }
    public void BeginRoute(Route route)
    {
        if (!session.Connected || !Observation.InGame) throw new InvalidOperationException("Log in and enter the game before travelling.");
        if (route.Start != Observation.RoomId) throw new InvalidOperationException("Replan from your current location.");
        if (Observation.Combat) throw new InvalidOperationException("Finish combat before travelling.");
        Route = route; routeIndex = 0; awaiting = null; Note($"Travelling: {route.Edges.Count} steps, {route.Policy} route");
    }
    public async Task TickAsync(double? time = null)
    {
        double now = time ?? clock.Elapsed.TotalSeconds; Observe();
        if (!session.Connected) { if (AutoAttack || Route is not null) Stop("Automation stopped: disconnected"); return; }
        var state = Observation;
        if (!state.InGame || session.PasswordMode || ManualBusy) return;
        if (state.Hp.HasValue && state.MaxHp > 0 && state.Hp * 100.0 / state.MaxHp <= character.LowHpPercent)
        { if (AutoAttack || Route is not null) Stop("Low health — automation stopped; take manual control"); return; }
        if (pendingTarget.HasValue && now > pendingTarget.Value.Deadline) { Stop("No attack acknowledgement; take manual control"); return; }
        if (refreshNeeded && AutoAttack && !state.Combat && now >= nextAttack)
        { refreshNeeded = false; await session.SendLineAsync("look"); return; }
        if (AutoAttack && !state.Combat && !pendingTarget.HasValue && now >= nextAttack)
        {
            string? target = state.Occupants.FirstOrDefault(n => atlas.Disposition(n) == "hostile" && !attacked.Contains(n));
            if (target is not null)
            {
                attacked.Add(target); pendingTarget = (target, now + 8); nextAttack = now + character.AttackInterval;
                Route = null; awaiting = null;
                await session.SendLineAsync(character.AttackPrefix.Trim() + " " + target); Note($"Auto attack: {character.AttackPrefix.Trim()} {target}"); return;
            }
        }
        if (Route is null || state.Combat || pendingTarget.HasValue) return;
        if (awaiting.HasValue)
        {
            if (state.RoomRevision > awaiting.Value.Revision)
            {
                if (state.RoomId != awaiting.Value.Edge.Target) { Stop("Unexpected destination — route stopped for orientation"); return; }
                routeIndex++; awaiting = null;
            }
            else if (now >= deadline) { Stop("Movement was not confirmed — route stopped"); return; }
            else return;
        }
        if (routeIndex >= Route.Edges.Count) { Route = null; Note("Arrived at destination"); return; }
        if (state.Occupants.Any(n => atlas.Disposition(n) is "hostile" or "conditional" or "unknown")) { Stop("Route paused: possible threat in this room"); return; }
        var edge = Route.Edges[routeIndex];
        if (state.RoomId != edge.Source) { Stop("Location changed — replan the route"); return; }
        expected = edge.Target; awaiting = (edge, state.RoomRevision); deadline = now + 8;
        await session.SendLineAsync(edge.Command); Note($"Step {routeIndex + 1}/{Route?.Edges.Count}: {edge.Command}");
    }
}
