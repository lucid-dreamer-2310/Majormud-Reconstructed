using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Windows;
using System.Windows.Data;
using System.IO;

namespace MajorMUD.ContentEditor;

public sealed class MainViewModel : ObservableObject
{
    private readonly ObservableCollection<ContentRecord> records = [];
    private readonly ICollectionView recordsView;
    private ContentRecord? selectedRecord;
    private ContentKind selectedKind = ContentKind.Item;
    private string dataDirectory = "No game-data folder selected";
    private string searchText = string.Empty;
    private string status = string.Empty;

    public MainViewModel()
    {
        recordsView = CollectionViewSource.GetDefaultView(records);
        recordsView.Filter = MatchesSearch;
    }

    public ICollectionView RecordsView => recordsView;
    public string DataDirectory { get => dataDirectory; private set => SetField(ref dataDirectory, value); }
    public string Status { get => status; set => SetField(ref status, value); }
    public string SearchText
    {
        get => searchText;
        set
        {
            if (SetField(ref searchText, value))
            {
                recordsView.Refresh();
            }
        }
    }
    public ContentRecord? SelectedRecord
    {
        get => selectedRecord;
        set
        {
            if (SetField(ref selectedRecord, value))
            {
                Raise(nameof(EditorHeading));
                Raise(nameof(EditorVisibility));
                Raise(nameof(RecordBytesText));
                Raise(nameof(SaveHint));
            }
        }
    }

    public string ListHeading => selectedKind == ContentKind.Item ? "Items" : "Known monsters";
    public string EditorHeading => SelectedRecord is null
        ? "Select a record"
        : $"{(SelectedRecord.Kind == ContentKind.Item ? "Item" : "Monster")} #{SelectedRecord.Number}";
    public Visibility EditorVisibility => SelectedRecord is null ? Visibility.Hidden : Visibility.Visible;
    public string RecordBytesText => SelectedRecord is null ? string.Empty
                                                           : $"{SelectedRecord.ExpectedLength} native record bytes";
    public string SaveHint => SelectedRecord is null ? "Open a folder and select a record."
                                                     : "A backup is created before the SQLite transaction begins.";

    public void OpenDirectory(string directory)
    {
        DataDirectory = Path.GetFullPath(directory);
        ShowKind(ContentKind.Item);
    }

    public void ShowKind(ContentKind kind)
    {
        if (DataDirectory.StartsWith("No game-data", StringComparison.Ordinal))
        {
            Status = "Choose the server's dats\\v1.11p folder first.";
            return;
        }
        var loaded = ContentDatabase.Load(DataDirectory, kind);
        selectedKind = kind;
        records.Clear();
        foreach (var record in loaded)
        {
            records.Add(record);
        }
        SearchText = string.Empty;
        SelectedRecord = records.FirstOrDefault();
        Raise(nameof(ListHeading));
        Status = $"Loaded {records.Count:N0} {(kind == ContentKind.Item ? "items" : "known monsters")} " +
                 $"from {ContentDatabase.DatabaseFileName(kind)}.";
    }

    public void RevertSelected()
    {
        if (SelectedRecord is null)
        {
            return;
        }
        var index = records.IndexOf(SelectedRecord);
        var reloaded = SelectedRecord.Reload();
        records[index] = reloaded;
        SelectedRecord = reloaded;
        Status = $"Reverted unsaved changes to #{reloaded.Number}.";
    }

    public void SaveSelected()
    {
        if (SelectedRecord is null)
        {
            return;
        }
        var changed = SelectedRecord.BuildChangedBlob();
        if (changed.SequenceEqual(SelectedRecord.OriginalSnapshot))
        {
            Status = "There are no changes to save.";
            return;
        }
        var backup = ContentDatabase.Save(DataDirectory, SelectedRecord, changed);
        SelectedRecord.AcceptSaved(changed);
        Status = $"Saved #{SelectedRecord.Number}. Backup: {backup}";
    }

    private bool MatchesSearch(object item)
    {
        if (item is not ContentRecord record || string.IsNullOrWhiteSpace(SearchText))
        {
            return true;
        }
        return record.Number.ToString().Contains(SearchText.Trim(), StringComparison.OrdinalIgnoreCase) ||
               record.Name.Contains(SearchText.Trim(), StringComparison.OrdinalIgnoreCase);
    }
}
