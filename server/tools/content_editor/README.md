# MajorMUD Content Editor

This Windows WPF editor changes the reconstructed runtime's existing item and
known-monster records without exposing raw SQLite BLOB bytes.

It supports:

- `wccitem2.db`: names, native description lines, combat/equipment values,
  flags, and ability lists.
- `wccknms2.db`: names, descriptions, stats, attacks, drops, text IDs,
  currencies, spells, and ability lists.
- Search by record ID or name, input range/length validation, optimistic
  conflict detection, SQLite `quick_check`, and a timestamped full-database
  backup before every save.

It edits documented fields only. Unknown native bytes, record IDs, Btrieve key
layout, and all records it does not touch remain unchanged. It does not add or
delete rows. Editing an item does not automatically reconcile shop inventory,
limited-item ownership, player inventory, or a related game rule.

## Build and run

From the repository root on Windows:

```powershell
.\server\build\content_editor.ps1
.\build\content-editor\MajorMUD Content Editor.exe
```

In the editor, select the host's `dats\v1.11p` folder. For a source checkout,
that is `server\dats\v1.11p`.

## Safe editing workflow

1. Stop `wgserver` cleanly with Ctrl+C and wait for it to exit.
2. Start the editor and open the data folder.
3. Select an item or monster, make the change, and choose **Save safely**.
4. The editor writes a full copy of the affected `.db` to `backups` beneath
   that data folder, then writes the new logical record in one SQLite
   transaction and checks the database.
5. Restart `wgserver`. Content is loaded into memory at startup, so a running
   host cannot see changes made on disk.

Keep the generated backup until the changed content has been tested. To undo
an edit, stop the host and replace the affected database with its backup.

The editor is Windows-only because it is WPF. The game server itself remains
portable to Windows, Linux, and macOS.

## Verification

The smoke test copies only the item and monster databases to a fresh ignored
folder under `build`, loads both formats, modifies one name in each copy, checks
that no undocumented byte moved, saves transactionally, confirms backups, and
reloads the copies:

```powershell
dotnet run --project .\server\tools\content_editor\tests\ContentEditor.Smoke.csproj -- .\server\dats\v1.11p
```
