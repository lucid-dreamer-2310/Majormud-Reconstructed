using System.Buffers.Binary;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Runtime.CompilerServices;
using System.Text;

namespace MajorMUD.ContentEditor;

public enum ContentKind
{
    Item,
    Monster
}

public abstract class ObservableObject : INotifyPropertyChanged
{
    public event PropertyChangedEventHandler? PropertyChanged;

    protected bool SetField<T>(ref T field, T value, [CallerMemberName] string? propertyName = null)
    {
        if (EqualityComparer<T>.Default.Equals(field, value))
        {
            return false;
        }
        field = value;
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
        return true;
    }

    protected void Raise([CallerMemberName] string? propertyName = null) =>
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
}

public sealed class EditableText : ObservableObject
{
    private string value;

    public EditableText(string label, string value)
    {
        Label = label;
        this.value = value;
    }

    public string Label { get; }
    public string Value
    {
        get => value;
        set => SetField(ref this.value, value);
    }
}

public sealed class MonsterDrop : ObservableObject
{
    private string itemNumber;
    private string uses;
    private string chance;

    public MonsterDrop(int slot, string itemNumber, string uses, string chance)
    {
        Slot = slot;
        this.itemNumber = itemNumber;
        this.uses = uses;
        this.chance = chance;
    }

    public int Slot { get; }
    public string ItemNumber { get => itemNumber; set => SetField(ref itemNumber, value); }
    public string Uses { get => uses; set => SetField(ref uses, value); }
    public string Chance { get => chance; set => SetField(ref chance, value); }
}

public sealed class MonsterAttack : ObservableObject
{
    private string type;
    private string accuracy;
    private string minimumDamage;
    private string maximumDamage;
    private string energy;

    public MonsterAttack(int slot, string type, string accuracy, string minimumDamage, string maximumDamage,
                         string energy)
    {
        Slot = slot;
        this.type = type;
        this.accuracy = accuracy;
        this.minimumDamage = minimumDamage;
        this.maximumDamage = maximumDamage;
        this.energy = energy;
    }

    public int Slot { get; }
    public string Type { get => type; set => SetField(ref type, value); }
    public string Accuracy { get => accuracy; set => SetField(ref accuracy, value); }
    public string MinimumDamage { get => minimumDamage; set => SetField(ref minimumDamage, value); }
    public string MaximumDamage { get => maximumDamage; set => SetField(ref maximumDamage, value); }
    public string Energy { get => energy; set => SetField(ref energy, value); }
}

public abstract class ContentRecord : ObservableObject
{
    private string name;
    private string group = "—";
    private string type = "—";
    private string level = "—";
    private string generation = "—";
    private string gameLimit = "—";
    private string activeUndead = "—";
    private string weightArmor = "—";
    private string hitPoints = "—";
    private string energyAlignment = "—";
    private string experience = "—";
    private string costWeapon = "—";
    private string damageResistance = "—";
    private string detailSummary = "—";

    protected ContentRecord(long databaseId, uint number, byte[] original, string name)
    {
        DatabaseId = databaseId;
        Number = number;
        Original = original;
        this.name = name;
    }

    public long DatabaseId { get; }
    public uint Number { get; }
    protected byte[] Original { get; private set; }
    internal byte[] OriginalSnapshot => (byte[])Original.Clone();
    public abstract ContentKind Kind { get; }
    public abstract int ExpectedLength { get; }
    public virtual string StatusFlagLabel => "Status flags";
    public virtual bool CanEditGroup => false;
    public virtual bool CanEditLevel => false;
    public virtual bool CanEditGeneration => false;
    public virtual bool CanEditExperience => false;
    public string Name { get => name; set => SetField(ref name, value); }
    public string Group { get => group; set => SetField(ref group, value); }
    public string Type { get => type; set => SetField(ref type, value); }
    public string Level { get => level; set => SetField(ref level, value); }
    public string Generation { get => generation; set => SetField(ref generation, value); }
    public string GameLimit { get => gameLimit; set => SetField(ref gameLimit, value); }
    public string ActiveUndead { get => activeUndead; set => SetField(ref activeUndead, value); }
    public string WeightArmor { get => weightArmor; set => SetField(ref weightArmor, value); }
    public string HitPoints { get => hitPoints; set => SetField(ref hitPoints, value); }
    public string EnergyAlignment { get => energyAlignment; set => SetField(ref energyAlignment, value); }
    public string Experience { get => experience; set => SetField(ref experience, value); }
    public string CostWeapon { get => costWeapon; set => SetField(ref costWeapon, value); }
    public string DamageResistance { get => damageResistance; set => SetField(ref damageResistance, value); }
    public string DetailSummary { get => detailSummary; set => SetField(ref detailSummary, value); }
    public ObservableCollection<EditableText> DescriptionLines { get; } = [];
    public ObservableCollection<MonsterDrop> Drops { get; } = [];
    public ObservableCollection<MonsterAttack> Attacks { get; } = [];
    public ObservableCollection<EditableText> AdvancedFields { get; } = [];

    public byte[] BuildChangedBlob()
    {
        var result = (byte[])Original.Clone();
        Write(result);
        return result;
    }

    public void AcceptSaved(byte[] bytes) => Original = bytes;
    public abstract ContentRecord Reload();
    protected abstract void Write(byte[] destination);
}

public sealed class ItemContentRecord : ContentRecord
{
    private const int NameOffset = 0x0ad;
    private const int DescriptionOffset = 0x0cb;
    private const int DescriptionLength = 61;
    private const int DescriptionCount = 8;

    private ItemContentRecord(long databaseId, byte[] bytes)
        : base(databaseId, RecordBytes.UInt32(bytes, 0), bytes, RecordBytes.Text(bytes, NameOffset, 30))
    {
        Type = RecordBytes.UInt16(bytes, 0x2f4).ToString();
        GameLimit = RecordBytes.Int16(bytes, 0x006).ToString();
        WeightArmor = $"{RecordBytes.UInt16(bytes, 0x2f2)} / {RecordBytes.UInt16(bytes, 0x342)}";
        HitPoints = $"{RecordBytes.UInt16(bytes, 0x33e)} / {RecordBytes.UInt16(bytes, 0x340)}";
        EnergyAlignment = $"{RecordBytes.UInt16(bytes, 0x320)} / {RecordBytes.Int16(bytes, 0x3de)}";
        CostWeapon = $"{RecordBytes.UInt16(bytes, 0x322)} / {RecordBytes.Int16(bytes, 0x394)}";
        DamageResistance = $"{RecordBytes.UInt16(bytes, 0x39c)} / {RecordBytes.Int16(bytes, 0x39a)}";
        ActiveUndead = $"{RecordBytes.Byte(bytes, 0x428)} / {RecordBytes.Byte(bytes, 0x42a)}";
        DetailSummary = $"uses {RecordBytes.Int16(bytes, 0x31e)}, armor type {RecordBytes.Int16(bytes, 0x396)}, " +
                        $"minimum strength {RecordBytes.Int16(bytes, 0x3a0)}, robable {RecordBytes.Byte(bytes, 0x42b)}";

        for (var index = 0; index < DescriptionCount; index++)
        {
            DescriptionLines.Add(new EditableText(
                $"Description line {index + 1}",
                RecordBytes.Text(bytes, DescriptionOffset + index * DescriptionLength, DescriptionLength)));
        }
        AdvancedFields.Add(new EditableText("Default uses", RecordBytes.Int16(bytes, 0x31e).ToString()));
        AdvancedFields.Add(new EditableText("Equipment requirement", RecordBytes.Byte(bytes, 0x398).ToString()));
        AdvancedFields.Add(new EditableText("Visibility", RecordBytes.Int16(bytes, 0x39e).ToString()));
        AdvancedFields.Add(new EditableText("Minimum strength", RecordBytes.Int16(bytes, 0x3a0).ToString()));
        AdvancedFields.Add(new EditableText("Currency index", RecordBytes.Byte(bytes, 0x429).ToString()));
        AdvancedFields.Add(new EditableText("Robable (0 or 1)", RecordBytes.Byte(bytes, 0x42b).ToString()));
        AdvancedFields.Add(new EditableText(
            "Discard on disconnect (0 or 1)", RecordBytes.Byte(bytes, 0x42c).ToString()));
        AdvancedFields.Add(new EditableText(
            "Ability IDs (20 comma-separated)", RecordBytes.UInt16List(bytes, 0x2f6, 20)));
        AdvancedFields.Add(new EditableText(
            "Ability values (20 comma-separated)", RecordBytes.Int16List(bytes, 0x3e2, 20)));
    }

    public override ContentKind Kind => ContentKind.Item;
    public override int ExpectedLength => 0x430;
    public override string StatusFlagLabel => "Non-droppable / retain";
    public static ItemContentRecord Read(long databaseId, byte[] bytes) => new(databaseId, bytes);
    public override ContentRecord Reload() => Read(DatabaseId, (byte[])Original.Clone());

    protected override void Write(byte[] destination)
    {
        RecordBytes.Text(destination, NameOffset, 30, Name, "Name");
        RecordBytes.Int16(destination, 0x006, GameLimit, "Game limit");
        RecordBytes.UInt16(destination, 0x2f2, RecordBytes.First(WeightArmor), "Weight");
        RecordBytes.UInt16(destination, 0x2f4, Type, "Type");
        RecordBytes.UInt16(destination, 0x33e, RecordBytes.First(HitPoints), "Minimum hit");
        RecordBytes.UInt16(destination, 0x340, RecordBytes.Second(HitPoints), "Maximum hit");
        RecordBytes.UInt16(destination, 0x342, RecordBytes.Second(WeightArmor), "Armor rating");
        RecordBytes.UInt16(destination, 0x320, RecordBytes.First(EnergyAlignment), "Energy addition");
        RecordBytes.Int16(destination, 0x3de, RecordBytes.Second(EnergyAlignment), "Speed");
        RecordBytes.UInt16(destination, 0x322, RecordBytes.First(CostWeapon), "Base cost");
        RecordBytes.Int16(destination, 0x394, RecordBytes.Second(CostWeapon), "Weapon type");
        RecordBytes.UInt16(destination, 0x39c, RecordBytes.First(DamageResistance), "Damage resistance");
        RecordBytes.Int16(destination, 0x39a, RecordBytes.Second(DamageResistance), "Accuracy");
        RecordBytes.Byte(destination, 0x428, RecordBytes.First(ActiveUndead), "Non-droppable");
        RecordBytes.Byte(destination, 0x42a, RecordBytes.Second(ActiveUndead), "Retain after uses");
        foreach (var (line, index) in DescriptionLines.Select((line, index) => (line, index)))
        {
            RecordBytes.Text(destination, DescriptionOffset + index * DescriptionLength, DescriptionLength,
                             line.Value, line.Label);
        }
        RecordBytes.Int16(destination, 0x31e, AdvancedFields[0].Value, AdvancedFields[0].Label);
        RecordBytes.Byte(destination, 0x398, AdvancedFields[1].Value, AdvancedFields[1].Label);
        RecordBytes.Int16(destination, 0x39e, AdvancedFields[2].Value, AdvancedFields[2].Label);
        RecordBytes.Int16(destination, 0x3a0, AdvancedFields[3].Value, AdvancedFields[3].Label);
        RecordBytes.Byte(destination, 0x429, AdvancedFields[4].Value, AdvancedFields[4].Label);
        RecordBytes.Byte(destination, 0x42b, AdvancedFields[5].Value, AdvancedFields[5].Label);
        RecordBytes.Byte(destination, 0x42c, AdvancedFields[6].Value, AdvancedFields[6].Label);
        RecordBytes.UInt16List(destination, 0x2f6, 20, AdvancedFields[7].Value, AdvancedFields[7].Label);
        RecordBytes.Int16List(destination, 0x3e2, 20, AdvancedFields[8].Value, AdvancedFields[8].Label);
    }
}

public sealed class MonsterContentRecord : ContentRecord
{
    private const int NameOffset = 0x036;
    private const int DescriptionOffset = 0x1d4;
    private const int DescriptionLength = 0x47;
    private const int DescriptionCount = 4;

    private MonsterContentRecord(long databaseId, byte[] bytes)
        : base(databaseId, RecordBytes.UInt32(bytes, 0), bytes, RecordBytes.Text(bytes, NameOffset, 30))
    {
        Group = RecordBytes.Int16(bytes, 0x54).ToString();
        Type = RecordBytes.UInt16(bytes, 0xaa).ToString();
        Level = RecordBytes.UInt32(bytes, 0x58).ToString();
        Generation = RecordBytes.UInt16(bytes, 0x5c).ToString();
        GameLimit = RecordBytes.UInt16(bytes, 0xa6).ToString();
        ActiveUndead = $"{RecordBytes.UInt16(bytes, 0xa8)} / {RecordBytes.Byte(bytes, 0xad)}";
        WeightArmor = $"{RecordBytes.Int16(bytes, 0x6a)} / {RecordBytes.Int16(bytes, 0x72)}";
        HitPoints = $"{RecordBytes.Int16(bytes, 0x78)} / {RecordBytes.Int16(bytes, 0x7c)}";
        EnergyAlignment = $"{RecordBytes.UInt16(bytes, 0x7a)} / {RecordBytes.UInt16(bytes, 0xae)}";
        Experience = RecordBytes.UInt32(bytes, 0x74).ToString();
        CostWeapon = RecordBytes.UInt32(bytes, 0x64).ToString();
        DamageResistance = $"{RecordBytes.Int16(bytes, 0x68)} / {RecordBytes.Int16(bytes, 0x70)}";
        DetailSummary = $"follow group {RecordBytes.Int16(bytes, 0x6c)}, followers {RecordBytes.Byte(bytes, 0xac)}, " +
                        $"magic resistance {RecordBytes.Int16(bytes, 0x70)}";

        for (var index = 0; index < DescriptionCount; index++)
        {
            DescriptionLines.Add(new EditableText(
                $"Description line {index + 1}",
                RecordBytes.Text(bytes, DescriptionOffset + index * DescriptionLength, DescriptionLength)));
        }
        for (var index = 0; index < 10; index++)
        {
            Drops.Add(new MonsterDrop(index + 1,
                                      RecordBytes.UInt32(bytes, 0xc0 + index * 4).ToString(),
                                      RecordBytes.Int16(bytes, 0xe8 + index * 2).ToString(),
                                      RecordBytes.Byte(bytes, 0xfc + index).ToString()));
        }
        for (var index = 0; index < 5; index++)
        {
            Attacks.Add(new MonsterAttack(index + 1,
                                          RecordBytes.Byte(bytes, 0x128 + index).ToString(),
                                          RecordBytes.UInt16(bytes, 0x12e + index * 2).ToString(),
                                          RecordBytes.Int16(bytes, 0x13e + index * 2).ToString(),
                                          RecordBytes.Int16(bytes, 0x148 + index * 2).ToString(),
                                          RecordBytes.Int16(bytes, 0x190 + index * 2).ToString()));
        }
        AdvancedFields.Add(new EditableText("Follow group", RecordBytes.Int16(bytes, 0x6c).ToString()));
        AdvancedFields.Add(new EditableText("Follow setting", RecordBytes.Int16(bytes, 0x6e).ToString()));
        AdvancedFields.Add(new EditableText("Maximum followers", RecordBytes.Byte(bytes, 0xac).ToString()));
        AdvancedFields.Add(new EditableText("Question text ID", RecordBytes.UInt32(bytes, 0x11c).ToString()));
        AdvancedFields.Add(new EditableText("Description text ID", RecordBytes.UInt32(bytes, 0x124).ToString()));
        AdvancedFields.Add(new EditableText("Move message ID", RecordBytes.UInt32(bytes, 0xb8).ToString()));
        AdvancedFields.Add(new EditableText("Death message ID", RecordBytes.UInt32(bytes, 0xbc).ToString()));
        AdvancedFields.Add(new EditableText("Runic currency", RecordBytes.UInt32(bytes, 0x108).ToString()));
        AdvancedFields.Add(new EditableText("Platinum currency", RecordBytes.UInt32(bytes, 0x10c).ToString()));
        AdvancedFields.Add(new EditableText("Gold currency", RecordBytes.UInt32(bytes, 0x110).ToString()));
        AdvancedFields.Add(new EditableText("Silver currency", RecordBytes.UInt32(bytes, 0x114).ToString()));
        AdvancedFields.Add(new EditableText("Copper currency", RecordBytes.UInt32(bytes, 0x118).ToString()));
        AdvancedFields.Add(new EditableText("Create spell ID", RecordBytes.UInt16(bytes, 0x1be).ToString()));
        AdvancedFields.Add(new EditableText("Death spell ID", RecordBytes.UInt16(bytes, 0x1ae).ToString()));
        AdvancedFields.Add(new EditableText("Spell IDs (5 comma-separated)", RecordBytes.UInt16List(bytes, 0x1c0, 5)));
        AdvancedFields.Add(new EditableText(
            "Spell thresholds (5 comma-separated)", RecordBytes.ByteList(bytes, 0x1ca, 5)));
        AdvancedFields.Add(new EditableText("Spell levels (5 comma-separated)", RecordBytes.ByteList(bytes, 0x1cf, 5)));
        AdvancedFields.Add(new EditableText(
            "Ability IDs (10 comma-separated)", RecordBytes.UInt16List(bytes, 0x7e, 10)));
        AdvancedFields.Add(new EditableText(
            "Ability values (10 comma-separated)", RecordBytes.Int16List(bytes, 0x92, 10)));
    }

    public override ContentKind Kind => ContentKind.Monster;
    public override int ExpectedLength => 0x2f4;
    public override string StatusFlagLabel => "Active / undead";
    public override bool CanEditGroup => true;
    public override bool CanEditLevel => true;
    public override bool CanEditGeneration => true;
    public override bool CanEditExperience => true;
    public static MonsterContentRecord Read(long databaseId, byte[] bytes) => new(databaseId, bytes);
    public override ContentRecord Reload() => Read(DatabaseId, (byte[])Original.Clone());

    protected override void Write(byte[] destination)
    {
        RecordBytes.Text(destination, NameOffset, 30, Name, "Name");
        RecordBytes.Int16(destination, 0x54, Group, "Group");
        RecordBytes.UInt16(destination, 0xaa, Type, "Type");
        RecordBytes.UInt32(destination, 0x58, Level, "Level / index");
        RecordBytes.UInt16(destination, 0x5c, Generation, "Generation index");
        RecordBytes.UInt16(destination, 0xa6, GameLimit, "Game limit");
        RecordBytes.UInt16(destination, 0xa8, RecordBytes.First(ActiveUndead), "Active");
        RecordBytes.Byte(destination, 0xad, RecordBytes.Second(ActiveUndead), "Undead");
        RecordBytes.Int16(destination, 0x6a, RecordBytes.First(WeightArmor), "Armor");
        RecordBytes.Int16(destination, 0x72, RecordBytes.Second(WeightArmor), "Backstab defense");
        RecordBytes.Int16(destination, 0x78, RecordBytes.First(HitPoints), "Maximum hit points");
        RecordBytes.Int16(destination, 0x7c, RecordBytes.Second(HitPoints), "Hit point regeneration");
        RecordBytes.UInt16(destination, 0x7a, RecordBytes.First(EnergyAlignment), "Energy");
        RecordBytes.UInt16(destination, 0xae, RecordBytes.Second(EnergyAlignment), "Alignment");
        RecordBytes.UInt32(destination, 0x74, Experience, "Experience");
        RecordBytes.UInt32(destination, 0x64, CostWeapon, "Weapon item number");
        RecordBytes.Int16(destination, 0x68, RecordBytes.First(DamageResistance), "Damage resistance");
        RecordBytes.Int16(destination, 0x70, RecordBytes.Second(DamageResistance), "Magic resistance");
        foreach (var (line, index) in DescriptionLines.Select((line, index) => (line, index)))
        {
            RecordBytes.Text(destination, DescriptionOffset + index * DescriptionLength, DescriptionLength,
                             line.Value, line.Label);
        }
        foreach (var (drop, index) in Drops.Select((drop, index) => (drop, index)))
        {
            RecordBytes.UInt32(destination, 0xc0 + index * 4, drop.ItemNumber, $"Drop {drop.Slot} item ID");
            RecordBytes.Int16(destination, 0xe8 + index * 2, drop.Uses, $"Drop {drop.Slot} uses");
            RecordBytes.Byte(destination, 0xfc + index, drop.Chance, $"Drop {drop.Slot} chance");
        }
        foreach (var (attack, index) in Attacks.Select((attack, index) => (attack, index)))
        {
            RecordBytes.Byte(destination, 0x128 + index, attack.Type, $"Attack {attack.Slot} type");
            RecordBytes.UInt16(destination, 0x12e + index * 2, attack.Accuracy, $"Attack {attack.Slot} accuracy");
            RecordBytes.Int16(destination, 0x13e + index * 2, attack.MinimumDamage,
                              $"Attack {attack.Slot} minimum damage");
            RecordBytes.Int16(destination, 0x148 + index * 2, attack.MaximumDamage,
                              $"Attack {attack.Slot} maximum damage");
            RecordBytes.Int16(destination, 0x190 + index * 2, attack.Energy, $"Attack {attack.Slot} energy");
        }
        RecordBytes.Int16(destination, 0x6c, AdvancedFields[0].Value, AdvancedFields[0].Label);
        RecordBytes.Int16(destination, 0x6e, AdvancedFields[1].Value, AdvancedFields[1].Label);
        RecordBytes.Byte(destination, 0xac, AdvancedFields[2].Value, AdvancedFields[2].Label);
        RecordBytes.UInt32(destination, 0x11c, AdvancedFields[3].Value, AdvancedFields[3].Label);
        RecordBytes.UInt32(destination, 0x124, AdvancedFields[4].Value, AdvancedFields[4].Label);
        RecordBytes.UInt32(destination, 0xb8, AdvancedFields[5].Value, AdvancedFields[5].Label);
        RecordBytes.UInt32(destination, 0xbc, AdvancedFields[6].Value, AdvancedFields[6].Label);
        RecordBytes.UInt32(destination, 0x108, AdvancedFields[7].Value, AdvancedFields[7].Label);
        RecordBytes.UInt32(destination, 0x10c, AdvancedFields[8].Value, AdvancedFields[8].Label);
        RecordBytes.UInt32(destination, 0x110, AdvancedFields[9].Value, AdvancedFields[9].Label);
        RecordBytes.UInt32(destination, 0x114, AdvancedFields[10].Value, AdvancedFields[10].Label);
        RecordBytes.UInt32(destination, 0x118, AdvancedFields[11].Value, AdvancedFields[11].Label);
        RecordBytes.UInt16(destination, 0x1be, AdvancedFields[12].Value, AdvancedFields[12].Label);
        RecordBytes.UInt16(destination, 0x1ae, AdvancedFields[13].Value, AdvancedFields[13].Label);
        RecordBytes.UInt16List(destination, 0x1c0, 5, AdvancedFields[14].Value, AdvancedFields[14].Label);
        RecordBytes.ByteList(destination, 0x1ca, 5, AdvancedFields[15].Value, AdvancedFields[15].Label);
        RecordBytes.ByteList(destination, 0x1cf, 5, AdvancedFields[16].Value, AdvancedFields[16].Label);
        RecordBytes.UInt16List(destination, 0x7e, 10, AdvancedFields[17].Value, AdvancedFields[17].Label);
        RecordBytes.Int16List(destination, 0x92, 10, AdvancedFields[18].Value, AdvancedFields[18].Label);
    }
}

internal static class RecordBytes
{
    private static readonly Encoding LegacyEncoding = Encoding.Latin1;

    public static byte Byte(byte[] value, int offset) => value[offset];
    public static short Int16(byte[] value, int offset) =>
        BinaryPrimitives.ReadInt16LittleEndian(value.AsSpan(offset, 2));
    public static ushort UInt16(byte[] value, int offset) =>
        BinaryPrimitives.ReadUInt16LittleEndian(value.AsSpan(offset, 2));
    public static uint UInt32(byte[] value, int offset) =>
        BinaryPrimitives.ReadUInt32LittleEndian(value.AsSpan(offset, 4));

    public static string Text(byte[] value, int offset, int length)
    {
        var span = value.AsSpan(offset, length);
        var terminator = span.IndexOf((byte)0);
        return LegacyEncoding.GetString(terminator >= 0 ? span[..terminator] : span).TrimEnd();
    }

    public static string UInt16List(byte[] value, int offset, int count) =>
        string.Join(", ", Enumerable.Range(0, count).Select(index => UInt16(value, offset + index * 2)));
    public static string Int16List(byte[] value, int offset, int count) =>
        string.Join(", ", Enumerable.Range(0, count).Select(index => Int16(value, offset + index * 2)));
    public static string ByteList(byte[] value, int offset, int count) =>
        string.Join(", ", Enumerable.Range(0, count).Select(index => Byte(value, offset + index)));

    public static void Text(byte[] value, int offset, int length, string text, string label)
    {
        if (text.IndexOf('\0') >= 0 || text.Any(character => character > 0xff))
        {
            throw new InvalidOperationException(
                $"{label} must use single-byte legacy characters and cannot contain a NUL.");
        }
        var encoded = LegacyEncoding.GetBytes(text);
        if (encoded.Length >= length)
        {
            throw new InvalidOperationException($"{label} is too long. It must fit in {length - 1} bytes.");
        }
        value.AsSpan(offset, length).Clear();
        encoded.CopyTo(value.AsSpan(offset));
    }

    public static string First(string pair) => Pair(pair, 0);
    public static string Second(string pair) => Pair(pair, 1);

    public static void Byte(byte[] value, int offset, string text, string label) =>
        value[offset] = ParseByte(text, label);
    public static void Int16(byte[] value, int offset, string text, string label) =>
        BinaryPrimitives.WriteInt16LittleEndian(value.AsSpan(offset, 2), ParseInt16(text, label));
    public static void UInt16(byte[] value, int offset, string text, string label) =>
        BinaryPrimitives.WriteUInt16LittleEndian(value.AsSpan(offset, 2), ParseUInt16(text, label));
    public static void UInt32(byte[] value, int offset, string text, string label) =>
        BinaryPrimitives.WriteUInt32LittleEndian(value.AsSpan(offset, 4), ParseUInt32(text, label));

    public static void ByteList(byte[] value, int offset, int count, string text, string label)
    {
        foreach (var (part, index) in List(text, count, label).Select((part, index) => (part, index)))
        {
            Byte(value, offset + index, part, $"{label} entry {index + 1}");
        }
    }

    public static void Int16List(byte[] value, int offset, int count, string text, string label)
    {
        foreach (var (part, index) in List(text, count, label).Select((part, index) => (part, index)))
        {
            Int16(value, offset + index * 2, part, $"{label} entry {index + 1}");
        }
    }

    public static void UInt16List(byte[] value, int offset, int count, string text, string label)
    {
        foreach (var (part, index) in List(text, count, label).Select((part, index) => (part, index)))
        {
            UInt16(value, offset + index * 2, part, $"{label} entry {index + 1}");
        }
    }

    private static string Pair(string value, int position)
    {
        var parts = value.Split('/', StringSplitOptions.TrimEntries);
        if (parts.Length != 2 || string.IsNullOrWhiteSpace(parts[position]))
        {
            throw new InvalidOperationException("Paired fields must contain exactly two numbers separated by '/'.");
        }
        return parts[position];
    }

    private static string[] List(string value, int count, string label)
    {
        var values = value.Split(',', StringSplitOptions.TrimEntries | StringSplitOptions.RemoveEmptyEntries);
        if (values.Length != count)
        {
            throw new InvalidOperationException($"{label} must contain exactly {count} comma-separated values.");
        }
        return values;
    }

    private static byte ParseByte(string value, string label) => Parse<byte>(value, byte.TryParse, label);
    private static short ParseInt16(string value, string label) => Parse<short>(value, short.TryParse, label);
    private static ushort ParseUInt16(string value, string label) => Parse<ushort>(value, ushort.TryParse, label);
    private static uint ParseUInt32(string value, string label) => Parse<uint>(value, uint.TryParse, label);

    private static T Parse<T>(string value, TryParser<T> parser, string label)
    {
        if (!parser(value.Trim(), System.Globalization.NumberStyles.Integer,
                    System.Globalization.CultureInfo.InvariantCulture, out var result))
        {
            throw new InvalidOperationException($"{label} must be a valid {typeof(T).Name} value.");
        }
        return result;
    }

    private delegate bool TryParser<T>(string value, System.Globalization.NumberStyles style,
                                       IFormatProvider provider, out T result);
}
