# Server settings: `server.json`

`wgserver --server server.json` turns on host accounts. Callers log on to the board before they reach the game, as on
Worldgroup 3.3, and the game starts at the caller's character without asking for an account again.

```powershell
.\wgserver.exe --dll .\wccmmud.dll --dat-dir .\dats\v1.11p --settings .\gameplay.ini --server .\server.json `
  --splash .\branding\splash.ans --menu .\branding\menu.json --bind 0.0.0.0 --port 2323
```

Without `--server` the host behaves as before: callers go to the host menu (or straight to the game) and the game
asks for its own account name.

## What a caller sees

The logon and signup follow Worldgroup 3.3's (`MAJORBBS.C` and `SIGNUP.C`) with its message texts, on a board that
asks only the sex question at signup.

1. The `WELCOME!` greeting with the board's `name` and `ONLINE 38400 BAUD AT <time> <date>`, then
   `If you already have a User-ID on this system, type it in and press ENTER. Otherwise type "new":`
2. **Logon:**
   - An unknown User-ID gets `Sorry, no such User-ID exists in our database.`
   - A User-ID that is already online gets `Sorry, that User-ID is already in use on the system at the moment.`
   - A known one asks `Enter your password:`; the password echoes as `*`. A wrong password gets
     `Sorry, the password you have given is incorrect.` and asks for it again.
   - Unknown User-IDs and wrong passwords each count as strikes; `max_login_attempts` strikes end the call with
     `Sorry, three strikes and you're out.` The count starts again once a User-ID is accepted.
3. **`new`:** the `Welcome, newcomer!` text, then:
   1. `Are you male, or female?` (built from `genders`; see below). Any other answer gets `Very funny.`
   2. The User-ID explanation and `Enter the User-ID you want to be known as:`. A refused User-ID gets Worldgroup's
      reason and `Enter the User-ID you want to use to identify yourself:`.
   3. A sample message (`From <User-ID>: How does this run so many users at once?`) and
      `Are you satisfied with your choice of User-ID (y/n)?`. Anything but `y` asks for another User-ID.
   4. The password explanation, `Enter the password you plan to use:` and
      `Please reenter your password for verification:`. Different entries start the password again.
   5. `WRITE YOUR INFORMATION DOWN`, and ENTER creates the account: `Welcome, then, to <name>!`
4. After logon or signup: the splash screen (`--splash`), then the host menu (`--menu`). With no menu, the caller goes
   straight into the game, and leaving the game ends the call.

Choosing MajorMUD opens the game's own menu (Enter the Realm, Topten Adventurers and so on) when `show_main_menu` is
on in `gameplay.ini`, or enters the realm at once when it is off. An account without a character then follows the
original module: the race list, the class list, the lawful question and the character editor, with the User-ID (cut to
10 characters) as the given name. Name validation refuses a name that is taken or is a monster's, and asks for a new
one; X there, or EXIT in the editor, leaves creation. An `ask` gender answer (Other) is asked male or female first,
because the game records the account's sex in the new character.

## Settings

```json
{
  "name": "Your Board Name Here",
  "username": { "min_length": 3, "max_length": 29, "digits": false, "punctuation": true },
  "password": { "min_length": 1, "max_length": 9, "allow_easy": false },
  "max_login_attempts": 3,
  "ask_gender": true,
  "genders": [
    { "key": "M", "label": "Male", "game_sex": "M" },
    { "key": "F", "label": "Female", "game_sex": "F" },
    { "key": "O", "label": "Other", "game_sex": "ask" }
  ]
}
```

The defaults are Worldgroup's own signup options; the Worldgroup option each setting stands for is in brackets.

| Name | Default | Meaning |
| --- | --- | --- |
| `name` | required | The board's name, shown in the greeting and the signup welcome. |
| `username.min_length`, `username.max_length` | 3, 29 | User-ID length, 3 to 29 (`MINUID`, `SGNUSZ`). Input stops at the maximum. |
| `username.digits` | false | Digits are allowed (`DIGALW`). The explanation then reads "letters, spaces, commas, periods, hyphens, and digits". |
| `username.punctuation` | true | Spaces, periods, commas, hyphens and apostrophes are allowed (`FULALW`). |
| `password.min_length`, `password.max_length` | 1, 9 | Password length (`MINPWD`; Worldgroup holds 9 characters). Up to 64. |
| `password.allow_easy` | false | A password may equal the User-ID or `PASSWORD` (`SAFPSW`). |
| `max_login_attempts` | 3 | Strikes before the call ends, 1 to 20. |
| `ask_gender` | true | Ask the sex question at signup (`ASKSEX`). When false, the game asks at character creation. |
| `genders` | Male, Female, Other | The answers, in order. `key` is what the caller types (the label works too). |
| `genders[].game_sex` | `ask` | What the game records: `M`, `F`, or `ask`. MajorMUD characters are male or female, so an `ask` answer is asked "male or female" when it creates its first character. |

**User-ID rules,** as Worldgroup checks them:
- Letters and underscores are always allowed; digits and punctuation as set above.
- No two spaces in a row, and no leading punctuation.
- `new`, `the`, `off` and `all` are refused.
- A User-ID typed all in lower case or ALL IN UPPER CASE is capitalized word by word (`login tester` becomes
  `Login Tester`).
- A User-ID that is taken or online is refused, ignoring case.

**Gender question:** Worldgroup asks only male or female. With the default list the question reads
`Are you male, female, or other?`; with just Male and Female it is Worldgroup's `Are you male, or female?`, word for
word.

**Passwords** are compared without regard to case, as on Worldgroup.

`username.letters`, `username.extra` and `username.first_must_be_letter` were v0.4.0 settings. They are still
accepted, so older files load, but they are ignored, and startup says so. Other unknown names and out-of-range values
stop the host at startup with the file name and the problem.

## Accounts file

Accounts are kept in `accounts.tsv` in the player-state directory (`state\` beside the server, or
`WCCMMUD_PLAYER_STATE_DIR`): one line per account with the User-ID, the gender key, a random salt, and a
PBKDF2-HMAC-SHA256 hash of the password in upper case. Accounts made by v0.4.0 hashed the password as typed and still
log in with it. Passwords themselves are never stored or logged. Deleting `state\` resets the accounts with the rest
of the world.

A character created before host accounts were turned on belongs to the first caller who signs up with the same
User-ID (ignoring case).
