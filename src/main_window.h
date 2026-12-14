// main_window.h - the launcher window
//
// Declares the one entry point into the window code: everything else about the window
// (layout, painting, event handling) is private to main_window.c.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#ifndef WSL_MAIN_WINDOW_H
#define WSL_MAIN_WINDOW_H

#include "common.h"

/// Call once at startup to register the window class, create the launcher window centered on the screen and show
/// it. Then run the message loop. The window ends the loop itself when it closes.
///
/// @param instance    The application instance.
/// @param iniPath  Path of the settings file; must stay valid for the life of the window.
/// @param showCommand    The show command from WinMain.
/// @return The window, or `nullptr` if it could not be created.
[[nodiscard]] HWND MainWindow_Create(HINSTANCE instance, const wchar_t* iniPath, int showCommand);

#endif
