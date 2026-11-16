# C++ coding standard

This standard covers the C++ under `server/`. The layout rules are in `.clang-format` and `.clang-tidy` at the
repository root, and the tools apply them. The naming rules are conventions; review checks them.

## Layout

- Indent with four spaces, never tabs. Lines are at most 120 columns. A wrapped line is indented four more.
- Opening braces go on their own line (Allman).
- Everything inside a namespace is indented one level, and a nested namespace adds another level.
- `public:`, `protected:` and `private:` are indented four spaces inside the class, and members eight.
- One empty line separates function, method, class and enum definitions. Consecutive declarations stay together.
- Nothing is collapsed onto one line: no one-line functions, `if` statements, loops or blocks.
- Every `if`, `else`, `for`, `while` and `do` body has braces, even a single statement.
- Includes stay in the order they are written; the formatter does not sort them.
- A namespace's closing brace names it: `} // namespace wccmmud::runtime`.
- Headers start with `#pragma once`.

```cpp
#pragma once

#include <cstdint>
#include <string>

namespace wccmmud::runtime
{
    constexpr int kNameValidationCyclesPerUpdate = 100;

    enum class LoginState
    {
        account,
        password,
        mainMenu,
    };

    class SessionTable final
    {
        public:
            bool Connect(std::uint32_t sessionId);
            void Disconnect(std::uint32_t sessionId);

            int Count() const
            {
                return count_;
            }

        private:
            void ReleaseSlot(int slot);

            int count_ = 0;
            std::string lastAccount_;
    };

    bool SessionTable::Connect(std::uint32_t sessionId)
    {
        if (sessionId == 0)
        {
            return false;
        }
        ++count_;
        return true;
    }

    void SessionTable::Disconnect(std::uint32_t sessionId)
    {
        ...
    }
} // namespace wccmmud::runtime
```

## Names

| What | Style | Example |
| --- | --- | --- |
| Classes, structs, enums, type aliases | PascalCase | `GameRuntime`, `LoginState` |
| Methods and free functions | PascalCase | `ConnectAccount`, `MakeWorldRestockRuntime` |
| Ported native functions | the original name | `ljngame_sttrou`, `decrement_evil_timers` |
| Parameters and locals | camelCase | `sessionId`, `pendingOutput` |
| Public and struct fields | camelCase | `hostUserId`, `characterPointsAt6FA` |
| Private class fields | camelCase with a trailing underscore | `data_`, `recoveryMarkerPath_` |
| Constants | `k` and PascalCase | `kNameValidationCyclesPerUpdate` |
| Enumerators | camelCase | `LoginState::mainMenu` |
| Namespaces | lower case | `wccmmud::runtime` |
| Files | lower case with underscores | `game_runtime.cpp`, `game_runtime.hpp` |

- **Methods and functions:** new methods and functions use PascalCase. Most existing ones are still camelCase
  (`connectAccount`). They are not renamed in bulk. A change that renames one uses PascalCase and updates every
  caller in the same change.
- **Ported native functions:** a function ported from the original module keeps its DLL or recovered-C name, in
  lower case with underscores, so it can be matched to the original and to
  [status/VERIFIED_METHODS.md](status/VERIFIED_METHODS.md), which lists methods by those names. This applies to
  `server/game/majormud/native/` and to the original's callbacks wherever they are implemented.
- **Record fields** may end with the field's offset in the original record (`levelOrGeneratorMaximumAt464`), so
  they can be traced to the original layout.

## Checking a change

Format the files you changed and check for missing braces before committing. `clang-tidy` needs the build's
compile commands, so configure the build with them once:

```sh
cmake -S server -B build/windows -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
clang-format -i <files>
clang-format --dry-run --Werror <files>
clang-tidy -p build/windows <.cpp files>
```

Formatting must never change behavior or output bytes. A change that only reformats is committed on its own, with
no other edits.

## Source shared with MajorMUD

The code under `server/game/majormud/` and `server/wgs/` is developed in the MajorMUD repository and copied here.
Both repositories use the same `.clang-format`, so copied files stay identical.
