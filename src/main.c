// main.c - entry point
//
// Starts COM, finds the settings file, creates the window and runs the message loop.
// Everything else is in main_window.c.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#include "main_window.h"
#include "settings.h"

#include <shlobj.h>

/// Initializes COM, locates the INI beside the exe, creates the window and pumps messages until it closes.
///
/// @param instance  The application instance.
/// @param previousInstance  Unused; always `nullptr` on Win32.
/// @param commandLine  Unused; the launcher takes no command line.
/// @param showCommand  The initial show command.
/// @return 0 after a normal run, 1 if the window could not be created.
int WINAPI WinMain(HINSTANCE instance, [[maybe_unused]] HINSTANCE previousInstance, [[maybe_unused]] LPSTR commandLine,
                   const int showCommand) {
    // COM is required by the folder picker
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    static wchar_t iniPath[MAX_PATH];
    Settings_IniPathForExe(iniPath, MAX_PATH);

    int exitCode = 1;
    HWND hwnd = MainWindow_Create(instance, iniPath, showCommand);
    if (hwnd) {
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            // IsDialogMessage provides Tab/Shift+Tab/arrow navigation and turns
            // Enter and Esc into WM_COMMAND IDOK / IDCANCEL.
            if (IsDialogMessageW(hwnd, &msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        exitCode = 0;
    }

    CoUninitialize();
    return exitCode;
}
