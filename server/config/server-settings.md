# Server settings: `server.json`

`wgserver --server server.json` turns on host accounts. Callers log in to the board before they reach the game, as on
Worldgroup, and the game starts at the caller's character without asking for an account again.

```powershell
.\wgserver.exe --dll .\wccmmud.dll --dat-dir .\dats\v1.11p --settings .\gameplay.ini --server .\server.json `
  --splash .\branding\splash.ans --menu .\branding\menu.json --bind 0.0.0.0 --port 2323
```

Without `--server` the host behaves as before: callers go to the host menu (or straight to the game) and the game
asks for its own account name.

## What a caller sees

1. A small banner with the board's `name`.
2. `If you already have a User-ID on this system, type it in and press ENTER. Otherwise type "NEW":`
3. An existing User-ID asks `Enter your password:` (not echoed). A wrong User-ID or password says
   `Incorrect User-ID or password.` and asks again; after `max_login_attempts` failures the call ends.
4. `NEW` asks for a User-ID, a password and a gender. A User-ID that breaks the rules below, or that is already
   taken (ignoring case), is refused with the reason, and the caller is asked again. ENTER on its own goes back.
5. After login or signup: the splash screen (`--splash`), then the host menu (`--menu`). With no menu, the caller goes
   straight into the game, and leaving the game ends the call.

Choosing MajorMUD opens the account's character, or offers to create one. Declining, or leaving character creation,
returns to the host menu. A User-ID that is already online cannot log in a second time.

## Settings

```json
{
  "name": "Your Board Name Here",
  "username": {
    "min_length": 3,
    "max_length": 20,
    "letters": true,
    "digits": true,
    "extra": " -'.",
    "first_must_be_letter": true
  },
  "password": { "min_length": 4, "max_length": 20 },
  "max_login_attempts": 3,
  "genders": [
    { "key": "M", "label": "Male", "game_sex": "M" },
    { "key": "F", "label": "Female", "game_sex": "F" },
    { "key": "O", "label": "Other", "game_sex": "ask" }
  ]
}
```

| Name | Default | Meaning |
| --- | --- | --- |
| `name` | required | The board's name, shown in the banner on connect. |
| `username.min_length`, `username.max_length` | 3, 20 | User-ID length. At most 29, the longest account name the game keeps. |
| `username.letters` | true | ASCII letters are allowed. |
| `username.digits` | true | Digits are allowed. |
| `username.extra` | `" -'."` | Other printable ASCII characters that are allowed. A User-ID cannot start or end with a space or hold two in a row. |
| `username.first_must_be_letter` | true | The first character must be a letter. |
| `password.min_length`, `password.max_length` | 4, 20 | Password length, 1 to 64. |
| `max_login_attempts` | 3 | Failed logins before the call ends, 1 to 20. |
| `genders` | Male, Female, Other | The choices offered at signup, in order. `key` is what the caller types (the label works too). |
| `genders[].game_sex` | `ask` | What the game records: `M`, `F`, or `ask`. MajorMUD characters are male or female, so an `ask` choice is asked "male or female" when it creates its first character. |

`NEW` cannot be used as a User-ID. Unknown names and out-of-range values stop the host at startup with the file name
and the problem.

## Accounts file

Accounts are kept in `accounts.tsv` in the player-state directory (`state\` beside the server, or
`WCCMMUD_PLAYER_STATE_DIR`): one line per account with the User-ID as typed, the gender key, a random salt, and a
PBKDF2-HMAC-SHA256 hash of the password. Passwords themselves are never stored or logged. Deleting `state\` resets
the accounts with the rest of the world.

A character created before host accounts were turned on belongs to the first caller who signs up with the same
User-ID (ignoring case).
