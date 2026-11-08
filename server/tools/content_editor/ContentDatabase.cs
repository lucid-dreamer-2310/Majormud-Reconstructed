using Microsoft.Data.Sqlite;
using System.Diagnostics;
using System.IO;

namespace MajorMUD.ContentEditor;

public static class ContentDatabase
{
    public static string DatabaseFileName(ContentKind kind) => kind == ContentKind.Item ? "wccitem2.db" : "wccknms2.db";

    public static IReadOnlyList<ContentRecord> Load(string directory, ContentKind kind)
    {
        var databasePath = DatabasePath(directory, kind);
        if (!File.Exists(databasePath))
        {
            throw new FileNotFoundException(
                $"The selected folder does not contain {DatabaseFileName(kind)}.", databasePath);
        }

        var expectedLength = kind == ContentKind.Item ? 0x430 : 0x2f4;
        var records = new List<ContentRecord>();
        using var connection = Open(databasePath, SqliteOpenMode.ReadOnly);
        using var command = connection.CreateCommand();
        command.CommandText = "SELECT id, data FROM data_t ORDER BY id";
        using var reader = command.ExecuteReader();
        while (reader.Read())
        {
            var bytes = (byte[])reader.GetValue(1);
            if (bytes.Length != expectedLength)
            {
                throw new InvalidDataException(
                    $"{Path.GetFileName(databasePath)} record {reader.GetInt64(0)} is {bytes.Length} bytes; " +
                    $"expected {expectedLength}.");
            }
            records.Add(kind == ContentKind.Item
                ? ItemContentRecord.Read(reader.GetInt64(0), bytes)
                : MonsterContentRecord.Read(reader.GetInt64(0), bytes));
        }
        return records;
    }

    public static string Save(string directory, ContentRecord record, byte[] replacement)
    {
        if (replacement.Length != record.ExpectedLength)
        {
            throw new InvalidOperationException("Refusing to save a record with an unexpected logical length.");
        }
        var databasePath = DatabasePath(directory, record.Kind);
        if (!File.Exists(databasePath))
        {
            throw new FileNotFoundException("The selected database no longer exists.", databasePath);
        }
        if (Process.GetProcessesByName("wgserver").Length != 0)
        {
            throw new InvalidOperationException(
                "wgserver is running on this computer. Stop it before editing game content.");
        }

        var backupDirectory = Path.Combine(directory, "backups");
        Directory.CreateDirectory(backupDirectory);
        var backupPath = Path.Combine(backupDirectory,
            $"{Path.GetFileNameWithoutExtension(databasePath)}.{DateTime.UtcNow:yyyyMMdd-HHmmssfff}.db.bak");
        File.Copy(databasePath, backupPath, false);

        using var connection = Open(databasePath, SqliteOpenMode.ReadWrite);
        using var transaction = connection.BeginTransaction();
        try
        {
            using var update = connection.CreateCommand();
            update.Transaction = transaction;
            update.CommandText = "UPDATE data_t SET data = $replacement WHERE id = $id AND data = $original";
            update.Parameters.AddWithValue("$replacement", replacement);
            update.Parameters.AddWithValue("$id", record.DatabaseId);
            update.Parameters.AddWithValue("$original", record.OriginalSnapshot);
            if (update.ExecuteNonQuery() != 1)
            {
                throw new InvalidOperationException(
                    "The record changed on disk after it was loaded. It was not overwritten; " +
                    "reopen the database and review the newer record.");
            }
            using var integrity = connection.CreateCommand();
            integrity.Transaction = transaction;
            integrity.CommandText = "PRAGMA quick_check";
            if (!string.Equals(integrity.ExecuteScalar() as string, "ok", StringComparison.OrdinalIgnoreCase))
            {
                throw new InvalidDataException("SQLite quick_check did not return ok; the edit was rolled back.");
            }
            transaction.Commit();
            return backupPath;
        }
        catch
        {
            transaction.Rollback();
            throw;
        }
    }

    private static SqliteConnection Open(string path, SqliteOpenMode mode)
    {
        var builder = new SqliteConnectionStringBuilder
        {
            DataSource = path,
            Mode = mode,
            Cache = SqliteCacheMode.Private,
            Pooling = false
        };
        var connection = new SqliteConnection(builder.ConnectionString);
        connection.Open();
        return connection;
    }

    private static string DatabasePath(string directory, ContentKind kind) =>
        Path.Combine(Path.GetFullPath(directory), DatabaseFileName(kind));
}
