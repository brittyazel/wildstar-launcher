# Wildstar Launcher
A custom WildStar launcher GUI where you can set some launch parameters and has some file checks

## Screenshot

![Wildstar Launcher screenshot](images/screenshot.png)

## Building

Build the Windows executable with MinGW-w64:

Set `DEST` to the desired output path before running the command, for example:

```bash
DEST="$PWD/wildstar-launcher.exe"
x86_64-w64-mingw32-gcc -O2 -mwindows -s wildstar-launcher.c -lole32 -lgdi32 -o "$DEST"
```

When a GitHub release is published, the release workflow builds `wildstar-launcher.exe` and attaches it to the release.
