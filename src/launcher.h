#ifndef WSL_LAUNCHER_H
#define WSL_LAUNCHER_H

#include "settings.h"

// Full path to WildStar64.exe for the given settings. Returns FALSE if it does not fit.
BOOL Launcher_GetExePath(const Settings *s, wchar_t *out, size_t outLen);

// Start WildStar with the configured server parameters. On success *process
// receives a handle the caller must close; on failure GetLastError() applies.
BOOL Launcher_Start(const Settings *s, HANDLE *process);

#endif
