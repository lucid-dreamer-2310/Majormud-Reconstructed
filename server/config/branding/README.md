# Host branding

A board can put its own name and art in front of the game. Two files, both optional, are passed to `wgserver`:

```powershell
.\wgserver.exe --dll .\wccmmud.dll --dat-dir .\dats\v1.11p --settings .\gameplay.ini --server .\server.json `
  --splash .\branding\splash.ans --menu .\branding\menu.json --bind 0.0.0.0 --port 2323
```

With neither option the host behaves as before: callers go straight to the game's account prompt. `--server` adds
host accounts and the board's name; see [server settings](../server-settings.md).

## Splash screen: `splash.ans`

Sent once: after the caller logs in when `--server` is used, otherwise as soon as a caller connects. It is plain text or ANSI art in CP437 (the encoding of most BBS art
editors, such as PabloDraw or TheDraw). Lines may end in CRLF or LF; a SAUCE record at the end of the file is
ignored. The supplied file is a placeholder box that says "YOUR BOARD NAME HERE".

## Menu tree: `menu.json`

The menu stands where Worldgroup's own top menu stood. The top menu must contain a `majormud` item.

```json
{
  "title": "\u001b[1;33mMain Menu\u001b[0m",
  "prompt": "\u001b[1;37mMain Menu (M,X): \u001b[0m",
  "items": [
    { "key": "M", "label": "MajorMUD", "action": "majormud" },
    { "key": "X", "label": "Exit", "action": "exit", "message": "\r\nThanks for visiting. Goodbye!" }
  ]
}
```

| Name | Where | Meaning |
| --- | --- | --- |
| `title` | menu | Text shown above the items. |
| `screen` | menu | An ANSI file, relative to `menu.json`, shown instead of the title and item list. |
| `prompt` | menu | Text shown after the menu; the default is `Make your selection: `. |
| `items` | menu | The choices, in display order. |
| `key` | item | What the caller types, matched without regard to case. Required and unique within a menu. |
| `label` | item | Text shown as `[key] . label`. |
| `action` | item | `majormud` (enter the game), `exit` (disconnect), `menu` (open the item's `menu`), `back` (return to the previous menu). |
| `message` | item | Text sent before the action runs. |
| `menu` | item | A nested menu object, for `action: "menu"`. |

`\u001b` writes an escape byte for ANSI colour; `\u` escapes are limited to `\u0000`–`ÿ` (CP437 bytes). Unknown
names, duplicate keys and other mistakes stop the host at startup with the file name and the problem.

## The MajorMUD entry screen

Set `show_main_menu = true` under `[character]` in `gameplay.ini` to show the game's own main menu after login, with
the version line and the `[MAJORMUD]:` prompt, as the original showed when a caller selected MajorMUD:

```text
 M A J O R  M U D v1.11p-WG3NT (Dec 30 2005 14:20:26)
{Realm Of Legends}
...
[E] . Enter the Realm
...
[X] . Exit Game

[MAJORMUD]:
```

`E` enters the realm. Leaving the realm returns the player to `[MAJORMUD]:`, and `X` there returns to the host menu.
The host menu's Exit disconnects.
