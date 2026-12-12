#ifndef WSL_WIDGETS_H
#define WSL_WIDGETS_H

#include "common.h"

typedef enum {
    BUTTON_SECONDARY,  // default styling
    BUTTON_PRIMARY,    // cyan call-to-action with gold corner accents
    BUTTON_CLOSE       // title-bar close, turns red on hover
} ButtonKind;

// Draw a 1px rectangular frame without filling the interior.
void Widgets_DrawFramedBox(HDC hdc, RECT rc, COLORREF border);

// Make an existing BUTTON control owner-drawn with hover tracking. The control
// must have been created with BS_OWNERDRAW.
void Widgets_StyleButton(HWND button, ButtonKind kind);

// Give an EDIT control vertical padding and a focus-aware themed border.
void Widgets_StyleEdit(HWND edit);

// Paint a button styled via Widgets_StyleButton; call from WM_DRAWITEM.
void Widgets_DrawButton(const DRAWITEMSTRUCT *dis);

#endif
