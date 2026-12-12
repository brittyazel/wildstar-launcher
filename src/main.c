#include "main_window.h"
#include "settings.h"

#include <shlobj.h>

// Entry point: initialize COM, locate the INI beside the exe, create the window, and pump messages.
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev;
    (void)lpCmd;

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);  // required by the folder picker

    static wchar_t iniPath[MAX_PATH];
    Settings_IniPathForExe(iniPath, MAX_PATH);

    int exitCode = 1;
    HWND hwnd = MainWindow_Create(hInst, iniPath, nShow);
    if (hwnd) {
        MSG msg;
        while (GetMessageW(&msg, NULL, 0, 0) > 0) {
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
