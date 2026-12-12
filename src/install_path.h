#ifndef WSL_INSTALL_PATH_H
#define WSL_INSTALL_PATH_H

#include "common.h"

// Normalize a Client64, Patch, or install-root path to the install root:
// forward slashes become backslashes, trailing separators and one known
// subdirectory name are removed.
void InstallPath_Normalize(const wchar_t *raw, wchar_t *out, size_t outLen);

// Join base and rel with a backslash. Returns FALSE (and empties out) if the
// result does not fit.
BOOL InstallPath_Join(wchar_t *out, size_t outLen, const wchar_t *base, const wchar_t *rel);

#endif
