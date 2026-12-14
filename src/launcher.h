// launcher.h - starting WildStar
//
// Works out where WildStar64.exe is and starts it with the private-server command line.
// No UI code.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#ifndef WSL_LAUNCHER_H
#define WSL_LAUNCHER_H

#include "settings.h"

/// Call to find the game executable for the given settings (`<installDir>\Client64\WildStar64.exe`). The file
/// is not checked for existence.
///
/// @param settings       The settings; `installDir` must already be normalized.
/// @param exePath     Receives the full path.
/// @param exePathCapacity  Size of `exePath`, in characters.
/// @return true if the path fit in `exePath`.
bool Launcher_GetExePath(const Settings* settings, wchar_t* exePath, size_t exePathCapacity);

/// Call to start WildStar with the configured server parameters. Validate the settings first. On success,
/// close the returned handle when you are done with it; on failure `GetLastError()` says why.
///
/// @param settings        The validated settings.
/// @param process  Receives the process handle on success; the caller must close it.
/// @return true if the process was started.
[[nodiscard]] bool Launcher_Start(const Settings* settings, HANDLE* process);

#endif
