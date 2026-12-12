# Wildstar Launcher
A custom WildStar launcher GUI where you can set some launch parameters and has some file checks

## Screenshot

![Wildstar Launcher screenshot](images/screenshot.png)

## Building

Build the Windows executable with MinGW-w64:

```bash
make
```

This produces `wildstar-launcher.exe`. Override the compiler with `make CC=...` if needed.

When a GitHub release is published, the release workflow runs `make` and attaches the executable to the release.

## Source layout

| File | Responsibility |
| --- | --- |
| `src/main.c` | Entry point and message loop |
| `src/main_window.c` | Window, layout, painting, and UI event handlers |
| `src/widgets.c` | Owner-drawn button and themed edit controls |
| `src/theme.c` | Palette, fonts, and brushes |
| `src/settings.c` | INI load/save, normalization, validation |
| `src/launcher.c` | Builds the command line and starts WildStar |
| `src/patchindex_check.c` | Parses `Patch.index` and checks/repairs `Patch\*.index` timestamps (no UI code) |
| `src/install_path.c` | Install-root path normalization and joining |
