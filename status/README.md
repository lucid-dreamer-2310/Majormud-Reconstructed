# Reconstruction method status

This is the public, privacy-safe snapshot of the native MajorMUD reconstruction ledger.
It lists method identifiers and their current classification without publishing the original
DLL, Worldgroup files, private behavior evidence, captures, or credentials.

Snapshot date: **2026-11-11**.

## Coverage

| Classification | Methods | Share |
| --- | ---: | ---: |
| [Verified](VERIFIED_METHODS.md) | 803 | 100% |
| [Still draft](REMAINING_METHODS.md) | 0 | 0% |
| **Total tracked native methods** | **803** | **100%** |

**Native method verification:** `803 / 803` — `[████████████████████] 100%`

## How to read this

- **Verified** means the private ledger records focused original-behavior verification for the method's stated boundary. It does not imply that every caller, service dependency, persistence path, or whole-game feature is complete.
- Eleven methods were verified on 2026-11-10 under a functional-equivalence bar: their results match the original, with recorded internal differences.
- **Still draft** means the method has not met that conservative verification threshold. A draft may already have a usable reconstruction in the public runtime, but it still has open behavior, caller, or integration work.
- The hexadecimal method identifiers are stable tracking labels. Entries named `FUN_...` are known code boundaries whose original symbolic names have not yet been recovered.
- This measures native-method verification only. It is not a gameplay-completeness percentage or estimate of remaining time.

## Inventories

- [Verified native methods (803)](VERIFIED_METHODS.md)
- [Remaining native methods (0)](REMAINING_METHODS.md)

The public lists are a maintained snapshot. Detailed evidence and the authoritative working ledger remain private so this repository can stay free of original binaries, data files, captures, and sensitive development material.
