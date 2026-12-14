// theme.h - colors, brushes and fonts
//
// The launcher's palette and the shared GDI brushes and fonts built from it.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#ifndef WSL_THEME_H
#define WSL_THEME_H

#include "common.h"

// Palette for backgrounds, borders, text and status states.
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

/// The shared GDI objects.
typedef struct {
    HBRUSH brMain; ///< Window background.
    HBRUSH brPanel; ///< Status card background.
    HBRUSH brInput; ///< Edit control background.
    HFONT fontTitle; ///< Banner title.
    HFONT fontSub; ///< Banner subtitle and checkbox text.
    HFONT fontLabel; ///< Field labels.
    HFONT fontInput; ///< Text typed into edit controls.
    HFONT fontButton; ///< Button captions.
} Theme;

/// The shared GDI resources; valid between `Theme_Create` and `Theme_Destroy`.
extern Theme g_theme;

/// Call once before creating any control: loads the embedded fonts and creates the brushes and fonts in
/// `g_theme`.
void Theme_Create();

/// Call once when the window is destroyed: deletes everything `Theme_Create` made.
void Theme_Destroy();

#endif
