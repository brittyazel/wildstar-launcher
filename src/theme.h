#ifndef WSL_THEME_H
#define WSL_THEME_H

#include "common.h"

// Application palette for backgrounds, borders, text, and status states.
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

typedef struct {
    HBRUSH brMain, brPanel, brInput;
    HFONT fontTitle, fontSub, fontLabel, fontInput, fontButton;
} Theme;

// Shared GDI resources; valid between Theme_Create and Theme_Destroy.
extern Theme g_theme;

void Theme_Create(void);
void Theme_Destroy(void);

#endif
