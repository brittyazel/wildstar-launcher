#include "widgets.h"

#include "theme.h"

static WNDPROC s_origButtonProc = NULL;
static WNDPROC s_origEditProc = NULL;
static HWND s_hoverButton = NULL;

// Draw a 1px frame with a null brush so the interior is untouched.
void Widgets_DrawFramedBox(HDC hdc, RECT rc, COLORREF border) {
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    HBRUSH oldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(pen);
}

// ---- Buttons ---------------------------------------------------------------

// Read the ButtonKind stored on a button by Widgets_StyleButton.
static ButtonKind KindOf(HWND hwnd) {
    return (ButtonKind)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
}

#define HOVER_TIMER_ID 1
#define HOVER_POLL_MS  60

// Stop hover tracking for a button and repaint it if it was the hovered one.
static void ClearHover(HWND hwnd) {
    KillTimer(hwnd, HOVER_TIMER_ID);
    if (s_hoverButton == hwnd) {
        s_hoverButton = NULL;
        InvalidateRect(hwnd, NULL, FALSE);
    }
}

// Hover is cleared by WM_MOUSELEAVE when it arrives, and by a polling timer as a
// fallback: mouse capture (while pressing) or a modal dialog can swallow the leave
// message, which would otherwise leave the button stuck in its hover color.
static LRESULT CALLBACK ButtonProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_MOUSEMOVE) {
        if (s_hoverButton != hwnd) {
            HWND prev = s_hoverButton;
            s_hoverButton = hwnd;
            if (prev) InvalidateRect(prev, NULL, FALSE);
            InvalidateRect(hwnd, NULL, FALSE);
            TRACKMOUSEEVENT tme = { sizeof tme, TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            SetTimer(hwnd, HOVER_TIMER_ID, HOVER_POLL_MS, NULL);
        }
    } else if (msg == WM_TIMER && wParam == HOVER_TIMER_ID) {
        POINT pt;
        GetCursorPos(&pt);
        if (WindowFromPoint(pt) != hwnd) ClearHover(hwnd);
        return 0;
    } else if (msg == WM_MOUSELEAVE || msg == WM_DESTROY) {
        ClearHover(hwnd);
    }
    return CallWindowProcW(s_origButtonProc, hwnd, msg, wParam, lParam);
}

// Subclass a button for hover tracking and remember its kind.
void Widgets_StyleButton(HWND button, ButtonKind kind) {
    SetWindowLongPtrW(button, GWLP_USERDATA, (LONG_PTR)kind);
    WNDPROC prev = (WNDPROC)SetWindowLongPtrW(button, GWLP_WNDPROC, (LONG_PTR)ButtonProc);
    if (!s_origButtonProc) s_origButtonProc = prev;
}

// Gold corner brackets on the primary button.
static void DrawGoldCorners(HDC hdc, const RECT *rc, HPEN restorePen) {
    HPEN gold = CreatePen(PS_SOLID, 2, COL_GOLD);
    SelectObject(hdc, gold);
    MoveToEx(hdc, rc->left + 1, rc->top + 8, NULL);
    LineTo(hdc, rc->left + 1, rc->top + 1);
    LineTo(hdc, rc->left + 8, rc->top + 1);
    MoveToEx(hdc, rc->right - 9, rc->bottom - 2, NULL);
    LineTo(hdc, rc->right - 2, rc->bottom - 2);
    LineTo(hdc, rc->right - 2, rc->bottom - 9);
    SelectObject(hdc, restorePen);
    DeleteObject(gold);
}

// Owner-draw a button, choosing colors for kind, hover, and pressed states.
void Widgets_DrawButton(const DRAWITEMSTRUCT *dis) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    ButtonKind kind = KindOf(dis->hwndItem);
    BOOL pressed = (dis->itemState & ODS_SELECTED) != 0;
    BOOL hover = (s_hoverButton == dis->hwndItem);

    COLORREF bg, border, text;
    if (kind == BUTTON_CLOSE) {
        bg = pressed ? RGB(180, 40, 45) : (hover ? COL_STATUS_ERR : COL_BG_HEADER);
        border = hover ? COL_STATUS_ERR : COL_CYAN_DIM;
        text = hover ? COL_TEXT_MAIN : COL_TEXT_MUTED;
    } else if (kind == BUTTON_PRIMARY) {
        bg = pressed ? RGB(0, 130, 165) : (hover ? COL_CYAN_HOVER : COL_CYAN_BTN);
        border = COL_CYAN;
        text = COL_TEXT_DARK;
    } else {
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
    GetWindowTextW(dis->hwndItem, label, 64);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, text);
    HFONT oldFont = (HFONT)SelectObject(hdc, g_theme.fontButton);
    if (pressed) OffsetRect(&rc, 1, 1);
    DrawTextW(hdc, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);

    // Keyboard focus outline, inset so it clears the border and gold corners.
    // ODS_NOFOCUSRECT is set by Windows until the user starts using the keyboard.
    if ((dis->itemState & ODS_FOCUS) && !(dis->itemState & ODS_NOFOCUSRECT)) {
        RECT focus = dis->rcItem;
        InflateRect(&focus, -4, -4);
        SetTextColor(hdc, text);
        DrawFocusRect(hdc, &focus);
    }
}

// ---- Edit controls ---------------------------------------------------------

// Non-client padding: 26px control height, 5px top/bottom centers the 14px font.
#define EDIT_PAD_X 6
#define EDIT_PAD_Y 5

// Edit subclass: inset the text area, paint the themed border, and redraw it on focus changes.
static LRESULT CALLBACK EditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCALCSIZE && wParam == TRUE) {
        NCCALCSIZE_PARAMS *p = (NCCALCSIZE_PARAMS *)lParam;
        p->rgrc[0].left   += EDIT_PAD_X;
        p->rgrc[0].right  -= EDIT_PAD_X;
        p->rgrc[0].top    += EDIT_PAD_Y;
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
        LRESULT res = CallWindowProcW(s_origEditProc, hwnd, msg, wParam, lParam);
        RedrawWindow(hwnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
        return res;
    }
    return CallWindowProcW(s_origEditProc, hwnd, msg, wParam, lParam);
}

// Subclass an edit control and force its frame to be recalculated.
void Widgets_StyleEdit(HWND edit) {
    WNDPROC prev = (WNDPROC)SetWindowLongPtrW(edit, GWLP_WNDPROC, (LONG_PTR)EditProc);
    if (!s_origEditProc) s_origEditProc = prev;
    SetWindowPos(edit, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
}
