# Contributing

## Code standards
- **Public and private, the C way.** A module's header is its public interface; everything else is private.
  Public functions are declared in the module's `.h` and named `Module_Action` (`Settings_Load`). Private
  functions are `static` in the `.c`. The build enforces this: `-Wmissing-prototypes` fails on a non-`static`
  function that no header declares.
- **Comment everything.** Every file starts with a header block saying what it is for, plus
  `SPDX-License-Identifier: AGPL-3.0-or-later`. Every function has a description comment directly above it.
  Add inline comments where the *why* is not obvious.
  Functions are documented with Doxygen `///` comments, so IDEs show them on hover:
  - A public function's full block (description, `@param`, `@return`) is on its declaration in the header, and
    the description says **how to use it**: when to call it, what to pass, what to check afterwards.
  - Its definition in the `.c` has a short description of **what it does**, directly above the function, with no
    `@param` or `@return`.
  - A `static` function gets the full block above its definition, describing what it does.
  - Notes about *how* the code works go inside the body as plain `//` comments, so the doc block stays
    attached to the function.
  - Struct and enum members, and constants, get a trailing `///<` comment.
- **C23.** Use `nullptr`, `constexpr` for constants, `[[nodiscard]]` and `[[maybe_unused]]`.
- **Warnings are errors.** The build uses `-Wall -Wextra -Werror`; keep it clean.

## Build
```
meson setup buildDir --cross-file cross/mingw64.txt
meson compile -C buildDir
```
