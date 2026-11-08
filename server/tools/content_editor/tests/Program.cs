using MajorMUD.ContentEditor;

if (args.Length != 1)
{
    Console.Error.WriteLine(
        "Usage: dotnet run --project server/tools/content_editor/tests/ContentEditor.Smoke.csproj " +
        "-- <dats-v111p-directory>");
    return 2;
}

var sourceDirectory = Path.GetFullPath(args[0]);
var required = new[] { "wccitem2.db", "wccknms2.db" };
if (required.Any(name => !File.Exists(Path.Combine(sourceDirectory, name))))
{
    Console.Error.WriteLine("The supplied directory must contain wccitem2.db and wccknms2.db.");
    return 2;
}

var runDirectory = Path.Combine(Directory.GetCurrentDirectory(), "build", "content-editor-smoke",
                                DateTime.UtcNow.ToString("yyyyMMdd-HHmmssfff"));
Directory.CreateDirectory(runDirectory);
foreach (var file in required)
{
    File.Copy(Path.Combine(sourceDirectory, file), Path.Combine(runDirectory, file));
}

var items = ContentDatabase.Load(runDirectory, ContentKind.Item);
var monsters = ContentDatabase.Load(runDirectory, ContentKind.Monster);
if (items.Count == 0 || monsters.Count == 0)
{
    throw new InvalidDataException("The fixture databases must each contain at least one record.");
}

VerifyRoundTrip(items[0], runDirectory, 0x0ad, 30);
VerifyRoundTrip(monsters[0], runDirectory, 0x036, 30);
Console.WriteLine(
    $"PASS: {items.Count:N0} items and {monsters.Count:N0} monsters loaded; " +
    $"isolated saves verified in {runDirectory}");
return 0;

static void VerifyRoundTrip(ContentRecord record, string directory, int nameOffset, int nameLength)
{
    var before = record.BuildChangedBlob();
    var testName = $"Editor smoke {record.Number}";
    record.Name = testName;
    var changed = record.BuildChangedBlob();
    if (before.Length != changed.Length ||
        Enumerable.Range(0, before.Length)
                  .Where(index => before[index] != changed[index])
                  .Any(index => index < nameOffset || index >= nameOffset + nameLength))
    {
        throw new InvalidDataException("Changing a name unexpectedly changed an undocumented record byte.");
    }

    var backup = ContentDatabase.Save(directory, record, changed);
    if (!File.Exists(backup))
    {
        throw new InvalidDataException("The content editor did not create its database backup.");
    }

    var loaded = ContentDatabase.Load(directory, record.Kind)
                                .Single(candidate => candidate.DatabaseId == record.DatabaseId);
    if (!string.Equals(loaded.Name, testName, StringComparison.Ordinal))
    {
        throw new InvalidDataException("The saved content record did not round-trip through SQLite.");
    }
}
