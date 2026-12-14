// widgets.h - owner-drawn buttons and themed edit controls
//
// Gives the standard BUTTON and EDIT controls the launcher's look by subclassing them,
// so the window code can create them in the usual way.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#ifndef WSL_WIDGETS_H
#define WSL_WIDGETS_H

#include "common.h"

/// The look of a button.
typedef enum {
    BUTTON_SECONDARY, ///< Default styling.
    BUTTON_PRIMARY, ///< Cyan call-to-action with gold corner accents.
    BUTTON_CLOSE ///< Title-bar close; turns red on hover.
} ButtonKind;

/// Call to draw a 1px rectangular frame without filling the inside.
///
/// @param hdc     The device context.
/// @param rect      The rectangle to frame.
/// @param border  The frame color.
void Widgets_DrawFramedBox(HDC hdc, RECT rect, COLORREF border);

/// Call right after creating a button to give it hover tracking and a kind. The control must have been created
/// with `BS_OWNERDRAW`; the window then calls `Widgets_DrawButton` from `WM_DRAWITEM`.
///
/// @param button  The button control.
/// @param kind    Its look.
void Widgets_StyleButton(HWND button, ButtonKind kind);

/// Call right after creating an EDIT control to give it vertical padding and a themed border that follows focus.
///
/// @param edit  The edit control.
void Widgets_StyleEdit(HWND edit);

/// Call from `WM_DRAWITEM` to paint a button that was styled with `Widgets_StyleButton`.
///
/// @param drawItem  The draw-item data from the message.
void Widgets_DrawButton(const DRAWITEMSTRUCT* drawItem);

#endif
