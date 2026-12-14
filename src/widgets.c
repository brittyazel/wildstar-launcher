// widgets.c - owner-drawn buttons and themed edit controls
//
// Subclasses BUTTON and EDIT controls: hover tracking and painting for buttons, a padded
// themed border for edit controls.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#include "widgets.h"

#include "theme.h"

static constexpr int HOVER_TIMER_ID = 1; ///< Timer that polls for the mouse leaving a button.
static constexpr int HOVER_POLL_MS = 60; ///< Poll interval, in milliseconds.

// Non-client padding of an edit control: 26px control height, 5px top/bottom centers the 14px font.
static constexpr int EDIT_PAD_X = 6; ///< Left and right padding, in pixels.
static constexpr int EDIT_PAD_Y = 5; ///< Top and bottom padding, in pixels.

/// The original window procedures that the subclasses forward to.
static WNDPROC s_origButtonProc = nullptr;
static WNDPROC s_origEditProc = nullptr;

/// The button the mouse is over, or `nullptr`.
static HWND s_hoverButton = nullptr;

/// Selects a pen and a null brush so the rectangle is outlined and the interior is untouched.
void Widgets_DrawFramedBox(HDC hdc, const RECT rect, const COLORREF border) {
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    HBRUSH oldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rect.left, rect.top, rect.right, rect.bottom);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(pen);
}

// ---- Buttons ---------------------------------------------------------------

/// Reads the kind stored on a button by `Widgets_StyleButton`.
///
/// @param hwnd  The button.
/// @return Its kind.
static ButtonKind KindOf(HWND hwnd) {
    return (ButtonKind)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
}

/// Stops hover tracking for a button and repaints it if it was the hovered one.
///
/// @param hwnd  The button.
static void ClearHover(HWND hwnd) {
    KillTimer(hwnd, HOVER_TIMER_ID);
    if (s_hoverButton == hwnd) {
        s_hoverButton = nullptr;
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

/// Button subclass: tracks which button is hovered and repaints on change.
///
/// @param hwnd    The button.
/// @param msg     The message.
/// @param wParam  Message data.
/// @param lParam  Message data.
/// @return The message result.
static LRESULT CALLBACK ButtonProc(HWND hwnd, const UINT msg, const WPARAM wParam, const LPARAM lParam) {
    // Hover is cleared by WM_MOUSELEAVE when it arrives, and by a polling timer as a
    // fallback: mouse capture (while pressing) or a modal dialog can swallow the leave
    // message, which would otherwise leave the button stuck in its hover color.
    if (msg == WM_MOUSEMOVE) {
        if (s_hoverButton != hwnd) {
            HWND prev = s_hoverButton;
            s_hoverButton = hwnd;
            if (prev) InvalidateRect(prev, nullptr, FALSE);
            InvalidateRect(hwnd, nullptr, FALSE);
            TRACKMOUSEEVENT tme = {.cbSize = sizeof tme, .dwFlags = TME_LEAVE, .hwndTrack = hwnd, .dwHoverTime = 0};
            TrackMouseEvent(&tme);
            SetTimer(hwnd, HOVER_TIMER_ID, HOVER_POLL_MS, nullptr);
        }
    }
    else if (msg == WM_TIMER && wParam == HOVER_TIMER_ID) {
        POINT pt;
        GetCursorPos(&pt);
        if (WindowFromPoint(pt) != hwnd) ClearHover(hwnd);
        return 0;
    }
    else if (msg == WM_MOUSELEAVE || msg == WM_DESTROY) {
        ClearHover(hwnd);
    }
    return CallWindowProcW(s_origButtonProc, hwnd, msg, wParam, lParam);
}

/// Stores the kind in the window's user data and installs `ButtonProc`.
void Widgets_StyleButton(HWND button, const ButtonKind kind) {
    SetWindowLongPtrW(button, GWLP_USERDATA, (LONG_PTR)kind);
    WNDPROC prev = (WNDPROC)SetWindowLongPtrW(button, GWLP_WNDPROC, (LONG_PTR)ButtonProc);
    if (!s_origButtonProc) s_origButtonProc = prev;
}

/// Draws the gold corner brackets on the primary button.
///
/// @param hdc         The device context.
/// @param rect          The button rectangle.
/// @param restorePen  The pen to select again afterwards.
static void DrawGoldCorners(HDC hdc, const RECT* rect, HPEN restorePen) {
    HPEN gold = CreatePen(PS_SOLID, 2, COL_GOLD);
    SelectObject(hdc, gold);
    MoveToEx(hdc, rect->left + 1, rect->top + 8, nullptr);
    LineTo(hdc, rect->left + 1, rect->top + 1);
    LineTo(hdc, rect->left + 8, rect->top + 1);
    MoveToEx(hdc, rect->right - 9, rect->bottom - 2, nullptr);
    LineTo(hdc, rect->right - 2, rect->bottom - 2);
    LineTo(hdc, rect->right - 2, rect->bottom - 9);
    SelectObject(hdc, restorePen);
    DeleteObject(gold);
}

/// Picks colors for the kind, hover and pressed states, then paints the fill, border, label and focus outline.
void Widgets_DrawButton(const DRAWITEMSTRUCT* drawItem) {
    HDC hdc = drawItem->hDC;
    RECT rc = drawItem->rcItem;
    const ButtonKind kind = KindOf(drawItem->hwndItem);
    const bool pressed = (drawItem->itemState & ODS_SELECTED) != 0;
    const bool hover = (s_hoverButton == drawItem->hwndItem);

    COLORREF bg, border, text;
    if (kind == BUTTON_CLOSE) {
        bg = pressed ? RGB(180, 40, 45) : (hover ? COL_STATUS_ERR : COL_BG_HEADER);
        border = hover ? COL_STATUS_ERR : COL_CYAN_DIM;
        text = hover ? COL_TEXT_MAIN : COL_TEXT_MUTED;
    }
    else if (kind == BUTTON_PRIMARY) {
        bg = pressed ? RGB(0, 130, 165) : (hover ? COL_CYAN_HOVER : COL_CYAN_BTN);
        border = COL_CYAN;
        text = COL_TEXT_DARK;
    }
    else {
        bg = pressed ? RGB(30, 44, 66) : (hover ? RGB(26, 39, 58) : COL_BG_PANEL);
        border = hover ? COL_CYAN : COL_CYAN_DIM;
        text = hover ? COL_CYAN : COL_TEXT_MAIN;
    }

    HBRUSH bgBrush = CreateSolidBrush(bg);
    FillRect(hdc, &rc, bgBrush);
    DeleteObject(bgBrush);

    HPEN pen = CreatePen(PS_SOLID, kind == BUTTON_PRIMARY ? 2 : 1, border);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    HBRUSH oldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    if (kind == BUTTON_PRIMARY) DrawGoldCorners(hdc, &rc, pen);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(pen);

    wchar_t label[64];
    GetWindowTextW(drawItem->hwndItem, label, 64);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, text);
    HFONT oldFont = (HFONT)SelectObject(hdc, g_theme.fontButton);
    if (pressed) OffsetRect(&rc, 1, 1);
    DrawTextW(hdc, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);

    // Keyboard focus outline, inset so it clears the border and gold corners.
    // ODS_NOFOCUSRECT is set by Windows until the user starts using the keyboard.
    if ((drawItem->itemState & ODS_FOCUS) && !(drawItem->itemState & ODS_NOFOCUSRECT)) {
        RECT focus = drawItem->rcItem;
        InflateRect(&focus, -4, -4);
        SetTextColor(hdc, text);
        DrawFocusRect(hdc, &focus);
    }
}

// ---- Edit controls ---------------------------------------------------------

/// Edit subclass: insets the text area, paints the themed border and redraws it on focus changes.
///
/// @param hwnd    The edit control.
/// @param msg     The message.
/// @param wParam  Message data.
/// @param lParam  Message data.
/// @return The message result.
static LRESULT CALLBACK EditProc(HWND hwnd, const UINT msg, const WPARAM wParam, const LPARAM lParam) {
    if (msg == WM_NCCALCSIZE && wParam == TRUE) {
        NCCALCSIZE_PARAMS* p = (NCCALCSIZE_PARAMS*)lParam;
        p->rgrc[0].left += EDIT_PAD_X;
        p->rgrc[0].right -= EDIT_PAD_X;
        p->rgrc[0].top += EDIT_PAD_Y;
        p->rgrc[0].bottom -= EDIT_PAD_Y;
        return 0;
    }
    if (msg == WM_NCPAINT) {
        HDC hdc = GetWindowDC(hwnd);
        RECT rc;
        GetWindowRect(hwnd, &rc);
        OffsetRect(&rc, -rc.left, -rc.top);

        HBRUSH bg = CreateSolidBrush(COL_BG_INPUT);
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);
        Widgets_DrawFramedBox(hdc, rc, GetFocus() == hwnd ? COL_CYAN : COL_CYAN_DIM);
        ReleaseDC(hwnd, hdc);
        return 0;
    }
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        const LRESULT res = CallWindowProcW(s_origEditProc, hwnd, msg, wParam, lParam);
        RedrawWindow(hwnd, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
        return res;
    }
    return CallWindowProcW(s_origEditProc, hwnd, msg, wParam, lParam);
}

/// Installs `EditProc` and forces the frame to be recalculated so the padding takes effect.
void Widgets_StyleEdit(HWND edit) {
    WNDPROC prev = (WNDPROC)SetWindowLongPtrW(edit, GWLP_WNDPROC, (LONG_PTR)EditProc);
    if (!s_origEditProc) s_origEditProc = prev;
    SetWindowPos(edit, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
}
