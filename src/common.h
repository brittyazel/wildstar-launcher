// common.h - shared Win32 setup
//
// Makes every translation unit build as Unicode and pulls in windows.h, so the
// rest of the project never has to repeat either.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#ifndef WSL_COMMON_H
#define WSL_COMMON_H

#ifndef UNICODE
#define UNICODE
#endif

#include <windows.h>

#endif
