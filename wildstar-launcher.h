#ifndef WILDSTAR_LAUNCHER_H
#define WILDSTAR_LAUNCHER_H

#ifndef UNICODE
#define UNICODE
#endif

#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>

// Stable control IDs used for lookup and WM_COMMAND dispatch throughout the UI.
#define ID_EDIT_DIR     101
#define ID_BTN_BROWSE   102
#define ID_EDIT_HOST    103
#define ID_EDIT_LANG    104
#define ID_EDIT_DCID    105
#define ID_LBL_STATUS   106
#define ID_BTN_FIXNOW   107
#define ID_CHK_AUTOSYNC 108
#define ID_BTN_SAVE     109
#define ID_BTN_LAUNCH   110
#define ID_BTN_MIN      111
#define ID_BTN_CLOSE    112

// FILETIME values use 100-nanosecond ticks; this is the two-second drift tolerance.
#define TWO_SECONDS_TICKS 20000000ULL

// Shared application palette for backgrounds, borders, text, and status states.
#define COL_BG_MAIN      RGB(14, 20, 31)
#define COL_BG_PANEL     RGB(20, 29, 44)
#define COL_BG_INPUT     RGB(11, 16, 25)
#define COL_BG_HEADER    RGB(10, 15, 24)
#define COL_CYAN         RGB(0, 212, 255)
#define COL_CYAN_DIM     RGB(24, 86, 112)
#define COL_CYAN_BTN     RGB(0, 168, 204)
#define COL_CYAN_HOVER   RGB(46, 224, 255)
#define COL_GOLD         RGB(245, 166, 35)
#define COL_TEXT_MAIN    RGB(232, 242, 252)
#define COL_TEXT_MUTED   RGB(138, 164, 194)
#define COL_TEXT_DARK    RGB(8, 14, 22)
#define COL_STATUS_OK    RGB(61, 220, 132)
#define COL_STATUS_ERR   RGB(255, 92, 92)

#endif
