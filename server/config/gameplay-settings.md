# Gameplay configuration

Edit [gameplay.ini](gameplay.ini), then restart the host. The supplied
`local-login.json` selects this file through `start-local.ps1`. For direct
C++ host launches, set the absolute path first:

```powershell
$env:WCCMMUD_WORLD_SETTINGS = 'C:\projects\Majormud\server\config\gameplay.ini'
```

With no environment variable, the DLL uses the defaults below. An explicitly
selected missing file fails initialization. Keys and sections are case
insensitive; comments start with `#` or `;`. Unknown keys, duplicate keys,
invalid values and out-of-range integers fail initialization with a file and
line number. Missing keys retain defaults. Boolean values accept true/false
or 1/0. There is currently no hot reload.

To use the stock HELP text and aliases, set `WCCMMUD_HELP_MCV` to the absolute
path of the original `WCCMMHLP.mcv` before starting the host. The reader keeps
the original message bytes, applies the target MCV's `%%` and `%c` conversions
using the configured TALKCHAR/YELLCHAR, and preserves its distinct CR/LF line
breaks. An invalid selected file fails HELP explicitly. Without this variable,
the host retains the documented local substitute catalog. The original MCV is
not bundled with the reconstruction source.

String values are unquoted game text. Leading/trailing whitespace is trimmed,
and `#`/`;` start comments as with numeric settings. Internal spaces and letter
case are retained; an empty value stays empty. The DLL emits these string bytes
as game text (CP437), so use that encoding for non-ASCII currency names.

## Temporary local testing bypasses

`development.bypass_play_credits=true` is the current default, as requested by
the user on 2026-10-16. It skips host play-credit checks, including their stored
player lookup, so missing Worldgroup keys or account balances cannot stop a
background character pass. Set it to `false` only for native billing comparison;
the reconstructed routines are preserved and a required unbound WG ledger/key
service still reports an explicit dependency gap.

`development.bypass_activation=true` is the current default, decided 2026-11-08
by the project owner. The reconstructed `init__wccmmud` path then skips the native
activation check (`apply_activation_code`, `0044f098`) and continues with the
stock user limit and no demo mode. The native routines are preserved and their
original-comparison checks still run against them. Set it to `false` to exercise
the recovered activation path.

The reconstructed x64 host itself has no activation gate. For the rebuilt x86 WG
host with the original DLL, use the existing
[`-DevelopmentBypassActivation` build mode](../../reconstruction/tools/wgserver_modern_build/README.md#full-original-dll-development-stage).
This is an explicit development policy, not evidence of original billing or
activation behavior.

## Connected settings

| Section / key | Default | Allowed range | Effect / evidence |
| --- | --- | --- | --- |
| death.normal_start_room | 2189 | 1..4294967295 | Map 1 respawn for legal score below 40; native initialization value |
| death.evil_start_room | 142 | 1..4294967295 | Map 1 respawn for legal score at least 40; native initialization value |
| death.lethal_health_threshold | -100 | -20000..0 | Native option 0x24 consumer; selected to match the configuration bundled with the exact target-DLL package, not a universal stock default |
| death.arena_rescue_enabled | true | true/false | Native type-5 rescue branch |
| death.evil_point_retention_percent | 50 | 0..100 | Original `EVILKEEP` numeric option 0x32; the target package supplies 50. `save_evil_points` keeps the full legal score on the same packed date, otherwise multiplies by this percentage with native DWORD arithmetic and signed truncation. |
| death.preserve_experience_on_reroll | true | true/false | Original `KEEPEXP` yes/no option 0x3f; target package value `YES`. Player flag 0x0400 must also be set through `SET KEEP` before final-death/reroll saves retain scaled experience. |
| logging.sys_log_deaths | 0 | signed 32-bit integer | Original `SYS_LOG_DEATHS`; exactly 1 sends death and suicide events to native `MMLog` |
| logging.track_limited | 0 | signed 32-bit integer | Original `TRACK_LIMITED`; any nonzero value logs limited-item owner changes through native `MMLog` |
| logging.mud_log_file | wccmmud.log | Up to 99 bytes | Original `LOGFILE` value; relative paths use the host's working directory |
| timing.medium_character_seconds | 3 | 1..3600 | Medium character callbacks and start of the native monster scan; original PE DWORD at 00482cc0 |
| timing.slow_character_seconds | 30 | 1..3600 | Slow character callbacks and start of the native monster scan; original PE DWORD at 00482cbc |
| timing.energy_seconds | 5 | 1..3600 | Native casting-round gate cadence; original PE DWORD at 00482d30 |
| timing.buffer_save_seconds | 300 | 1..20000 | Private buffer-save callback cadence; the target V1.11p package's `SECBUFF` option is 300. The PE's 60 is a pre-reload value. This host setting is read at startup; WG option reload is still unbound. |
| timing.character_saves_per_cycle | 1 | 1..32767 | Original `BUFTOSAV` numeric option 0x15; the target package supplies 1. Each background-other pass rereads this live limit while advancing the native rotating player cursor. The PE pre-reload value is 5. |
| timing.inactivity_seconds | 5000 | 60..32000 | Original `INACTIVE` numeric option 0x3d; the target package supplies 5000. The native callback marks an ordinary user on one scan and disconnects them only if they remain idle at a later scan. The PE pre-reload value is 3600. |
| timing.initialization_rate | 80 | 10..20000 | Recovery preload work budget, WG option `0x35`; target package `INITRATE` is 80. The PE's 100 is a pre-option value. Clean startup does not yet run native preload. |
| timing.poll_save_multiplier | 750 | 10..2000 | Shared polling counter reset factor, WG option `0x36`; target package `POLLRATE` is 750. The PE's 200 is a pre-option value. This is not a timer in seconds. |
| timing.exit_update_seconds | 300 | 1..86400 | Native exit-update delay multiplier; original PE DWORD at 004884c0 |
| caches.bankbook_maximum_slot | 127 | 1..32767 | Host cache sizing, maximum slot index rather than slot count |
| caches.monster_maximum_slot | 1023 | 10..32767 | Original monster-cache bound/hash divisor, WG option 0x18; 1023 is an explicit host sizing default. Allocates bound + 1 slots; native scheduler cursors stop before the upper slot. |
| caches.room_maximum_slot | 1023 | 10..32767 | Original room-cache bound/hash divisor and diagnostic suffix, WG option 0x16. Allocates bound + 1 slots; 1023 is an explicit host sizing default. |
| caches.gang_maximum_slot | 10 | 3..32767 | Original gang-cache bound and replacement limit, WG option 0x20. The target package and local original-WGS capture use maximum slot 10, allocating 11 slots. |
| economy.maximum_bank_balance | 0 | 0..4294967295 | Original MAXIMUM_BANK_BALANCE consumer; zero disables its native cache-load cap |
| economy.user_currency_name | Krabby Patties | Single-line text | WG string option 0x23, copied unchanged to both singular/plural fifth-currency labels; the exact target V1.11p package supplies `Krabby Patties` |
| economy.gender_change_gold_cost | 5000 | -1..32000 | Gold crowns charged by `SET GENDER`, WG option `0x41`. The target V1.11p package and a local original-DLL replay both use 5000; the PE value -1 is only its pre-reload sentinel. Negative one disables the command and zero makes it free. |
| reports.maximum_top_count | 30 | 10..3000 | Original `MAXTOP` numeric option 0x31; the target package supplies 30. Ordinary player and gang requests above it are capped unless the native privilege callback permits more. |
| reports.show_top_experience | true | true/false | Live Omniverse TOP/TOPTEN includes the Experience column; host display setting |
| reports.exp_in_topgang | 0 | 0..255 | Original `EXP_IN_TOPGANG` byte `004906c0`; nonzero shows ordinary gang XP/rollovers independently of player TOPTEN. The supplied example INI sets 1 to match the Stock capture. |
| reports.show_lawful_reputation | true | true/false | Live Omniverse WHO labels lawful characters; host display setting |
| world.kid_gloves | 0 | -2147483648..2147483647 | Original KID_GLOVES action flag. Nonzero restores earlier taken item IDs after failed PRICE/TAKEITEM; original charges are discarded and restored uses are zero. |
| world.combat_room_policy | 0 | 0..2 | Native game-mode byte 004906c9 for room admission, movement and retaliation; zero is a provisional host default |
| world.sysop_lightning_all_players | true | true/false | Original `LIGHTEVY` yes/no option 0x40 and byte 00482d99; the target package supplies `YES`. False retains the native legal-level-5 restriction. |
| world.maximum_hostile_level_difference | 100 | -1..100 | Original `LVLDIFF` numeric option 0x39; the target package supplies 100. ROB, PvP combat and hostile spell targeting consume it; -1 refuses ordinary hostile targeting, and game mode 2 forces 100 after reload. The PE pre-reload value is 10. |
| world.restricted_lifestyle_rules | true | true/false | ROB uses original option 0x47, initially 1; game mode 2 disables it as native reload does |
| economy.gang_house_experience_base | 1000 | 0..32767 | BUY gang-house service uses original GANGEXP option 0x42; the target package supplies 1000 and native multiplication by 10,000 retains DWORD wrap |
| training.maximum_level | 2 | 1..100 | TRAIN reads byte 00482d90 from original DEMOLVL option 0x37; the target package supplies 2 |
| training.override_level_limit | false | true/false | Explicit local privilege input for haskey(00482db0), string option 0x0d; false is a host default |
| training.lives_per_level | 5 | -32768..32767 | Original initializer writes DWORD 5 at 00482cd8; TRAIN consumes its low WORD and retains life-count truncation |
| training.extra_experience_levels | 10 | 0..16 | Original `XTRALVL` numeric option 0x25; target package value 10. Production monster-combat XP awards use level plus this offset as the native gain ceiling. |
| character.show_main_menu | false | true/false | Host policy: after login, show the native MajorMUD main menu (`prf_menu`, `[MAJORMUD]:` prompt) as WGS did when a user selected the module. `E` or `P` enters the realm through the host login path, because native `enterGame` still needs unreconstructed WGS full-screen services; the other options run natively. Quitting the realm returns to `[MAJORMUD]:`, and `X` there leaves the module. See [host branding](branding/README.md). |
| character.blank_lastname_allowed | 0 | 0..255 | Native `BLANK_LASTNAME_ALLOWED` byte at 004906d0; nonzero permits a blank family name on creation and training |
| input.profanity_filter | false | true/false | WG yes/no option 0x34; target PROFCHEK default NO. Uses supplied Worldgroup predicate at native communication call sites. |
| input.talk_character_byte | 46 | 0..255 | Original `TALKCHAR` character option 0x21; target package value `.` (CP437 byte 46). Used by slow-speech parsing, `SET TALK`/`SET SPEECH` guidance and AutoPlay speech. |
| input.yell_character_byte | 34 | 0..255 | Original `YELLCHAR` character option 0x22; target package value `"` (CP437 byte 34). Used by input parsing, current/adjacent-room yelling and AutoPlay's `Help me!` yell. |

Both respawn rooms must exist in the selected content on map 1. Room death
redirects and arena rescue can take precedence over the ordinary respawn.

`reports.exp_in_topgang` initializes the recovered `IniSettings` byte at world
startup. This host schema accepts stored byte values 0–255; it does not emulate
the original INI parser's `atol` overflow/truncation or hot reload. The native
parser remains unchanged. See the [gang-report comparison](../../reconstruction/evidence/gang-display-2026-10-11/README.md).

The live capture established death between -99 and -108 HP. It cannot prove
an exact threshold. The recovered `RuntimeOptionSettings` initializer is -10;
WGServer subsequently replaces it with numeric option `0x24`, whose accepted
range is -20000 through 0. Release documentation names -15 as the product
default. The package containing the exact target DLL is configured for -100,
but that same message file contains customized currency and progression values.
Another public 1.11p package is configured for -200. The supplied -100 setting
therefore reproduces the target package while remaining a host choice. A value
such as -50 is also valid board configuration. See the
[configuration evidence](../../reconstruction/reference/majormud/configuration-evidence/README.md).

The bank cap preserves native behavior: `get_bankbook_data` clamps on cache
load, but its cache-hit path returns before that clamp. It is not a strict
per-deposit limit. Changing that behavior requires separate native evidence
and an authorized correction.

## Growing the configuration

The typed schema is [runtime_settings.def](../game/majormud/runtime/runtime_settings.def).
Each entry owns its type, default, range, description and evidence; it drives
the loader and `RuntimeSettings::describe()` metadata. Add an entry only with
a connected consumer, then update the sample INI and this document.

The [recovered inventory](../../reconstruction/CONFIGURATION_INVENTORY.md)
currently lists 86 original INI and WGServer entries. Most do not yet have a
host binding. Do not put those names into this INI until they are connected.
Original INI parsing/reload and WGServer option access remain preserved in
`server/game/majormud/native/core`; this strict host configuration does not replace them.
The supplied host can replace its profanity table from `GALPFN.DTA`; the
standalone runtime currently uses the matching 55-entry built-in table and
does not load a custom compiled list.

Transport paths, bind address, port, RNG seed and harness combat interval
remain in `local-login.json`. DAT-derived items, races, classes, rooms and
monsters remain content records. Addon settings require their own provenance.

The supplied host can replace its profanity table from `GALPFN.DTA`; this
standalone binding uses the matching 55-entry built-in table. Custom compiled
lists and the loader lifecycle remain open.
