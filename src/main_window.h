#ifndef WSL_MAIN_WINDOW_H
#define WSL_MAIN_WINDOW_H

#include "common.h"

// Register the window class, create the launcher window centered on screen, and
// show it. iniPath must stay valid for the life of the window. Returns NULL on failure.
HWND MainWindow_Create(HINSTANCE hInst, const wchar_t *iniPath, int nShow);

#endif
