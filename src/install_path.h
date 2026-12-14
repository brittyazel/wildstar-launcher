// install_path.h - install folder path helpers
//
// Normalizes whatever the user typed or picked down to the WildStar install root,
// and joins path pieces without overflowing a buffer.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#ifndef WSL_INSTALL_PATH_H
#define WSL_INSTALL_PATH_H

#include "common.h"

/// Call on any path the user gave you (an install root, its `Client64` folder or its `Patch` folder) to get the
/// install root. Forward slashes become backslashes, trailing separators are removed, and one trailing
/// `\Client64` or `\Patch` is cut off.
///
/// @param enteredPath     The path as entered.
/// @param installRoot     Receives the install root, always null-terminated.
/// @param installRootCapacity  Size of `installRoot`, in characters.
void InstallPath_Normalize(const wchar_t* enteredPath, wchar_t* installRoot, size_t installRootCapacity);

/// Call to build `baseFolder\relativePath` safely. Check the result: on false the text did not fit and `joinedPath` is empty.
///
/// @param joinedPath     Receives the joined path.
/// @param joinedPathCapacity  Size of `joinedPath`, in characters.
/// @param baseFolder    The folder.
/// @param relativePath     The name or relative path to append.
/// @return true if the joined path fit in `joinedPath`.
[[nodiscard]] bool InstallPath_Join(wchar_t* joinedPath, size_t joinedPathCapacity, const wchar_t* baseFolder,
                                    const wchar_t* relativePath);

#endif
