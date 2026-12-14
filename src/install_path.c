// install_path.c - install folder path helpers
//
// Normalizes the install folder the user typed or picked and joins path pieces without
// overflowing a buffer.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#include "install_path.h"

#include <wchar.h>

/// Checks, ignoring case, that the first `textLength` characters of `text` end with `suffix`.
///
/// @param text       The text to look at.
/// @param textLength     How many characters of `text` to consider.
/// @param suffix  The ending to look for.
/// @return true if it ends with `suffix`.
static bool HasSuffixNoCase(const wchar_t* text, const size_t textLength, const wchar_t* suffix) {
    const size_t sl = wcslen(suffix);
    return textLength >= sl && _wcsicmp(text + textLength - sl, suffix) == 0;
}

/// Copies the path, fixes the slashes, strips trailing separators and one known subfolder name.
void InstallPath_Normalize(const wchar_t* enteredPath, wchar_t* installRoot, size_t installRootCapacity) {
    // copy first, then edit in place; the last character is always the terminator
    wcsncpy(installRoot, enteredPath, installRootCapacity - 1);
    installRoot[installRootCapacity - 1] = L'\0';

    for (size_t i = 0; installRoot[i]; i++) {
        if (installRoot[i] == L'/') installRoot[i] = L'\\';
    }

    size_t len = wcslen(installRoot);
    while (len > 0 && installRoot[len - 1] == L'\\') installRoot[--len] = L'\0';

    if (HasSuffixNoCase(installRoot, len, L"\\Client64")) {
        installRoot[len - wcslen(L"\\Client64")] = L'\0';
    }
    else if (HasSuffixNoCase(installRoot, len, L"\\Patch")) {
        installRoot[len - wcslen(L"\\Patch")] = L'\0';
    }
}

/// Formats `baseFolder\relativePath` and treats any truncation as failure, leaving `joinedPath` empty.
bool InstallPath_Join(wchar_t* joinedPath, const size_t joinedPathCapacity, const wchar_t* baseFolder,
                      const wchar_t* relativePath) {
    const int n = _snwprintf(joinedPath, joinedPathCapacity, L"%ls\\%ls", baseFolder, relativePath);
    if (n < 0 || (size_t)n >= joinedPathCapacity) {
        joinedPath[0] = L'\0';
        return false;
    }
    return true;
}
