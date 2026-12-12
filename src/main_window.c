#include "main_window.h"

#include "install_path.h"
#include "launcher.h"
#include "patchindex_check.h"
#include "resource_ids.h"
#include "settings.h"
#include "theme.h"
#include "widgets.h"

#include <shlobj.h>
#include <stdio.h>

// ---- Control IDs -----------------------------------------------------------

enum {
    ID_EDIT_DIR = 101,
    ID_BTN_BROWSE,
    ID_EDIT_HOST,
    ID_EDIT_LANG,
    ID_EDIT_DCID,
    ID_LBL_STATUS,
    ID_BTN_FIXNOW,
    ID_CHK_AUTOSYNC,
    ID_BTN_SAVE,
    ID_BTN_LAUNCH,
    ID_BTN_CLOSE
};

// ---- Layout ----------------------------------------------------------------

#define WIN_W          616
#define WIN_H          304
#define HEADER_H       62
#define HEADER_ICON_SIZE 48  // logo in the banner's top-left corner
#define HEADER_ICON_X    16
#define HEADER_ICON_Y    7
#define HEADER_TEXT_X    74  // banner text starts to the right of the logo
#define CLOSE_BTN_X    576
#define CARD_TOP       162   // recessed status panel
#define CARD_BOTTOM    238
#define CARD_MARGIN    16

// ---- State -----------------------------------------------------------------

typedef enum { SYNC_UI_OK, SYNC_UI_DRIFT, SYNC_UI_ERROR } SyncUiState;

typedef struct {
    const wchar_t *iniPath;
    SyncUiState syncUi;
    HWND lastFocus;  // control to refocus when the window is reactivated
    HICON headerIcon;  // logo drawn in the banner
} WindowState;

// Fetch the per-window state stored at creation time.
// Load the embedded app icon at an exact pixel size, so each use (header, taskbar,
// Alt+Tab) gets the closest entry from the .ico instead of a scaled copy.
static HICON LoadAppIcon(HINSTANCE hInst, int width, int height) {
    return (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, width, height, LR_DEFAULTCOLOR);
}

static WindowState *StateOf(HWND hwnd) {
    return (WindowState *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
}

// ---- Settings <-> controls -------------------------------------------------

// Collect the control values into a normalized Settings struct.
static void ReadSettings(HWND hwnd, Settings *s) {
    GetDlgItemTextW(hwnd, ID_EDIT_DIR, s->installDir, MAX_PATH);
    GetDlgItemTextW(hwnd, ID_EDIT_HOST, s->host, SETTINGS_HOST_MAX);
    GetDlgItemTextW(hwnd, ID_EDIT_LANG, s->lang, SETTINGS_LANG_MAX);
    GetDlgItemTextW(hwnd, ID_EDIT_DCID, s->realmDc, SETTINGS_DC_MAX);
    s->autoSync = IsDlgButtonChecked(hwnd, ID_CHK_AUTOSYNC) == BST_CHECKED;
    Settings_Normalize(s);
}

// Push a Settings struct into the controls.
static void ShowSettings(HWND hwnd, const Settings *s) {
    SetDlgItemTextW(hwnd, ID_EDIT_DIR, s->installDir);
    SetDlgItemTextW(hwnd, ID_EDIT_HOST, s->host);
    SetDlgItemTextW(hwnd, ID_EDIT_LANG, s->lang);
    SetDlgItemTextW(hwnd, ID_EDIT_DCID, s->realmDc);
    CheckDlgButton(hwnd, ID_CHK_AUTOSYNC, s->autoSync ? BST_CHECKED : BST_UNCHECKED);
}

// ---- Sync status -----------------------------------------------------------

// Re-check the manifest for the entered directory and update the status label and its color state.
static void RefreshSyncStatus(HWND hwnd) {
    WindowState *st = StateOf(hwnd);
    wchar_t dir[MAX_PATH], text[256];
    GetDlgItemTextW(hwnd, ID_EDIT_DIR, dir, MAX_PATH);

    PatchIndexResult r = PatchIndex_Check(dir, FALSE);
    if (r.status == PATCH_INDEX_MISSING) {
        st->syncUi = SYNC_UI_ERROR;
        swprintf(text, 256, L"Patch.index NOT FOUND IN DIRECTORY");
    } else if (r.status == PATCH_INDEX_INVALID) {
        st->syncUi = SYNC_UI_ERROR;
        swprintf(text, 256, L"Patch.index IS INVALID OR UNSUPPORTED");
    } else if (r.checked == 0) {
        st->syncUi = SYNC_UI_ERROR;
        swprintf(text, 256, L"NO MATCHING PATCH FILES FOUND");
    } else if (r.drifted == 0) {
        st->syncUi = SYNC_UI_OK;
        swprintf(text, 256, L"IN SYNC  (%d PATCH FILES CHECKED)", r.checked);
    } else {
        st->syncUi = SYNC_UI_DRIFT;
        swprintf(text, 256, L"DRIFT DETECTED: %d OF %d FILES > 2S", r.drifted, r.checked);
    }

    HWND label = GetDlgItem(hwnd, ID_LBL_STATUS);
    SetWindowTextW(label, text);
    InvalidateRect(label, NULL, TRUE);
}

// Repair drifted timestamps on demand and report the outcome in a message box.
static void SyncNow(HWND hwnd) {
    wchar_t dir[MAX_PATH], msg[256];
    GetDlgItemTextW(hwnd, ID_EDIT_DIR, dir, MAX_PATH);
    PatchIndexResult r = PatchIndex_Check(dir, TRUE);
    RefreshSyncStatus(hwnd);

    if (r.status != PATCH_INDEX_OK) {
        MessageBoxW(hwnd, r.status == PATCH_INDEX_MISSING
                        ? L"Could not read Patch\\Patch.index in the selected folder."
                        : L"Patch\\Patch.index has an unsupported layout.",
                    L"Manifest Error", MB_OK | MB_ICONWARNING);
    } else if (r.drifted == 0) {
        MessageBoxW(hwnd, L"All Patch\\*.index files already match their Patch.index manifest timestamps (within 2s).",
                    L"Manifest Verified", MB_OK | MB_ICONINFORMATION);
    } else if (r.fixed == r.drifted) {
        swprintf(msg, 256, L"Synced %d out-of-sync Patch\\*.index file(s) to their Patch.index manifest timestamps.", r.fixed);
        MessageBoxW(hwnd, msg, L"Manifest Synced", MB_OK | MB_ICONINFORMATION);
    } else {
        swprintf(msg, 256, L"Synced %d of %d out-of-sync file(s). The rest could not be written (read-only or in use?).",
                 r.fixed, r.drifted);
        MessageBoxW(hwnd, msg, L"Manifest Partially Synced", MB_OK | MB_ICONWARNING);
    }
}

// ---- Command handlers ------------------------------------------------------

// Normalize the form, show the normalized values, and write them to the INI file.
static void SaveConfig(HWND hwnd) {
    Settings s;
    ReadSettings(hwnd, &s);
    ShowSettings(hwnd, &s);  // reflect normalization
    if (!Settings_Save(&s, StateOf(hwnd)->iniPath)) {
        MessageBoxW(hwnd, L"Could not write wildstar-launcher.ini. Is the folder writable?",
                    L"Config Error", MB_OK | MB_ICONWARNING);
    }
}

// Let the user pick the install folder, normalize it, and refresh the sync status.
static void BrowseFolder(HWND hwnd) {
    BROWSEINFOW bi = { 0 };
    bi.hwndOwner = hwnd;
    bi.lpszTitle = L"Select your WildStar folder (containing Client64 and Patch):";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;

    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;

    wchar_t path[MAX_PATH], root[MAX_PATH];
    if (SHGetPathFromIDListW(pidl, path)) {
        InstallPath_Normalize(path, root, MAX_PATH);
        SetDlgItemTextW(hwnd, ID_EDIT_DIR, root);
        RefreshSyncStatus(hwnd);
    }
    CoTaskMemFree(pidl);
}

// Validate and save settings, optionally sync timestamps, start WildStar, then exit when it does.
static void LaunchGame(HWND hwnd) {
    Settings s;
    ReadSettings(hwnd, &s);
    ShowSettings(hwnd, &s);

    const wchar_t *problem = Settings_Validate(&s);
    if (problem) {
        MessageBoxW(hwnd, problem, L"Invalid Settings", MB_OK | MB_ICONWARNING);
        return;
    }
    Settings_Save(&s, StateOf(hwnd)->iniPath);

    if (s.autoSync) {
        PatchIndex_Check(s.installDir, TRUE);
        RefreshSyncStatus(hwnd);
    }

    HANDLE process;
    if (!Launcher_Start(&s, &process)) {
        wchar_t exe[MAX_PATH] = L"", err[MAX_PATH + 128];
        Launcher_GetExePath(&s, exe, MAX_PATH);
        swprintf(err, MAX_PATH + 128, L"Failed to launch:\n%ls\n\nError code: %lu", exe, GetLastError());
        MessageBoxW(hwnd, err, L"WildStar Launcher Error", MB_ICONERROR);
        return;
    }

    // Stay out of the way while the game runs, then exit with it.
    ShowWindow(hwnd, SW_HIDE);
    WaitForSingleObject(process, INFINITE);
    CloseHandle(process);
    DestroyWindow(hwnd);
}

// Enter pressed somewhere in the window: activate the focused push button, or
// launch when focus is on a text field or checkbox.
static void HandleEnter(HWND hwnd) {
    HWND focus = GetFocus();
    if (focus && GetParent(focus) == hwnd &&
        (GetWindowLongPtrW(focus, GWL_STYLE) & BS_TYPEMASK) == BS_OWNERDRAW) {
        SendMessageW(focus, BM_CLICK, 0, 0);
    } else {
        LaunchGame(hwnd);
    }
}

// ---- Control creation ------------------------------------------------------

// Create a static label with the label font; id is 0 for plain labels.
static HWND AddLabel(HWND parent, const wchar_t *text, int id, int x, int y, int w, int h) {
    HWND c = CreateWindowW(L"STATIC", text, WS_VISIBLE | WS_CHILD, x, y, w, h,
                           parent, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_theme.fontLabel, TRUE);
    return c;
}

// Create a themed single-line edit control limited to maxChars - 1 characters.
static HWND AddEdit(HWND parent, int id, int x, int y, int w, int h, DWORD style, int maxChars) {
    HWND c = CreateWindowW(L"EDIT", L"", WS_VISIBLE | WS_CHILD | WS_TABSTOP | style, x, y, w, h,
                           parent, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_theme.fontInput, TRUE);
    SendMessageW(c, EM_LIMITTEXT, (WPARAM)(maxChars - 1), 0);
    Widgets_StyleEdit(c);
    return c;
}

// Create an owner-drawn button of the given kind.
static HWND AddButton(HWND parent, const wchar_t *text, int id, int x, int y, int w, int h, ButtonKind kind) {
    // The close button stays out of the tab order; Esc closes the window instead.
    DWORD tabStop = (kind == BUTTON_CLOSE) ? 0 : WS_TABSTOP;
    HWND c = CreateWindowW(L"BUTTON", text, WS_VISIBLE | WS_CHILD | BS_OWNERDRAW | tabStop, x, y, w, h,
                           parent, (HMENU)(INT_PTR)id, NULL, NULL);
    Widgets_StyleButton(c, kind);
    return c;
}

// Create every child control at its fixed position, row by row.
static void CreateControls(HWND hwnd) {
    AddButton(hwnd, L"X", ID_BTN_CLOSE, CLOSE_BTN_X, 10, 28, 24, BUTTON_CLOSE);

    // Row 1: install directory
    AddLabel(hwnd, L"INSTALL DIRECTORY", 0, 24, 87, 145, 18);
    AddEdit(hwnd, ID_EDIT_DIR, 176, 82, 320, 26, ES_AUTOHSCROLL, MAX_PATH);
    AddButton(hwnd, L"BROWSE...", ID_BTN_BROWSE, 506, 81, 86, 28, BUTTON_SECONDARY);

    // Row 2: server host, locale, DC ID
    AddLabel(hwnd, L"SERVER ADDRESS", 0, 24, 127, 145, 18);
    AddEdit(hwnd, ID_EDIT_HOST, 176, 122, 214, 26, ES_AUTOHSCROLL, SETTINGS_HOST_MAX);
    AddLabel(hwnd, L"LANG", 0, 404, 127, 52, 18);
    AddEdit(hwnd, ID_EDIT_LANG, 458, 122, 38, 26, ES_CENTER, SETTINGS_LANG_MAX);
    AddLabel(hwnd, L"DC ID", 0, 508, 127, 40, 18);
    AddEdit(hwnd, ID_EDIT_DCID, 550, 122, 42, 26, ES_CENTER, SETTINGS_DC_MAX);

    // Row 3: manifest status panel
    AddLabel(hwnd, L"PATCH FILE STATUS", 0, 24, 178, 145, 18);
    AddLabel(hwnd, L"CHECKING...", ID_LBL_STATUS, 178, 178, 316, 22);
    AddButton(hwnd, L"SYNC NOW", ID_BTN_FIXNOW, 506, 172, 86, 28, BUTTON_SECONDARY);

    // Row 4: auto-sync checkbox
    HWND chk = CreateWindowW(L"BUTTON", L" Auto-sync patch file timestamps when drift exceeds 2 seconds",
                             WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX, 24, 212, 540, 20,
                             hwnd, (HMENU)ID_CHK_AUTOSYNC, NULL, NULL);
    SendMessageW(chk, WM_SETFONT, (WPARAM)g_theme.fontSub, TRUE);

    // Row 5: actions
    AddButton(hwnd, L"SAVE CONFIG", ID_BTN_SAVE, 304, 250, 122, 34, BUTTON_SECONDARY);
    AddButton(hwnd, L"LAUNCH WILDSTAR", ID_BTN_LAUNCH, 438, 250, 154, 34, BUTTON_PRIMARY);
}

// ---- Painting --------------------------------------------------------------

// Paint the title banner, logo, accent bar, and header text.
static void PaintHeader(HDC hdc, const RECT *client, HICON logo) {
    RECT hdr = { 1, 1, client->right - 1, HEADER_H };
    HBRUSH hb = CreateSolidBrush(COL_BG_HEADER);
    FillRect(hdc, &hdr, hb);
    DeleteObject(hb);

    if (logo) {
        DrawIconEx(hdc, HEADER_ICON_X, HEADER_ICON_Y, logo, HEADER_ICON_SIZE, HEADER_ICON_SIZE, 0, NULL, DI_NORMAL);
    }

    // Cyan accent bar with a gold segment below the header.
    HPEN cyan = CreatePen(PS_SOLID, 2, COL_CYAN);
    HPEN oldPen = (HPEN)SelectObject(hdc, cyan);
    MoveToEx(hdc, 1, HEADER_H, NULL);
    LineTo(hdc, client->right - 1, HEADER_H);
    DeleteObject(cyan);

    HPEN gold = CreatePen(PS_SOLID, 2, COL_GOLD);
    SelectObject(hdc, gold);
    MoveToEx(hdc, HEADER_TEXT_X, HEADER_H, NULL);
    LineTo(hdc, HEADER_TEXT_X + 106, HEADER_H);
    SelectObject(hdc, oldPen);
    DeleteObject(gold);

    SetBkMode(hdc, TRANSPARENT);
    HFONT oldFont = (HFONT)SelectObject(hdc, g_theme.fontTitle);
    SetTextColor(hdc, COL_TEXT_MAIN);
    RECT title = { HEADER_TEXT_X, 10, CLOSE_BTN_X - 11, 36 };
    DrawTextW(hdc, L"WILDSTAR", -1, &title, DT_LEFT | DT_SINGLELINE);

    SetTextColor(hdc, COL_CYAN);
    RECT tag = { HEADER_TEXT_X + 114, 10, CLOSE_BTN_X - 11, 36 };
    DrawTextW(hdc, L"// COMMUNITY LAUNCHER", -1, &tag, DT_LEFT | DT_SINGLELINE);

    SelectObject(hdc, g_theme.fontSub);
    SetTextColor(hdc, COL_TEXT_MUTED);
    RECT sub = { HEADER_TEXT_X + 1, 37, CLOSE_BTN_X - 11, 55 };
    DrawTextW(hdc, L"PRIVATE SERVER LAUNCHER & PATCH MANIFEST SYNC", -1, &sub,
              DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, oldFont);
}

// Paint the background, header, status card, and outer border.
static void PaintWindow(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT client;
    GetClientRect(hwnd, &client);

    FillRect(hdc, &client, g_theme.brMain);
    PaintHeader(hdc, &client, StateOf(hwnd)->headerIcon);

    RECT card = { CARD_MARGIN, CARD_TOP, client.right - CARD_MARGIN, CARD_BOTTOM };
    FillRect(hdc, &card, g_theme.brPanel);
    Widgets_DrawFramedBox(hdc, card, COL_CYAN_DIM);

    Widgets_DrawFramedBox(hdc, client, COL_CYAN);
    EndPaint(hwnd, &ps);
}

// Static controls inside the status card sit on the panel color, others on the window color.
static LRESULT StaticColors(HWND hwnd, HDC hdc, HWND ctrl) {
    int id = GetDlgCtrlID(ctrl);
    SetBkMode(hdc, TRANSPARENT);

    if (id == ID_LBL_STATUS) {
        SetTextColor(hdc, StateOf(hwnd)->syncUi == SYNC_UI_OK ? COL_STATUS_OK : COL_STATUS_ERR);
        return (LRESULT)g_theme.brPanel;
    }
    if (id == ID_CHK_AUTOSYNC) {
        SetTextColor(hdc, COL_TEXT_MAIN);
        return (LRESULT)g_theme.brPanel;
    }

    SetTextColor(hdc, COL_TEXT_MUTED);
    RECT rc;
    GetWindowRect(ctrl, &rc);
    MapWindowPoints(HWND_DESKTOP, hwnd, (LPPOINT)&rc, 2);
    BOOL inCard = rc.top >= CARD_TOP && rc.bottom <= CARD_BOTTOM;
    return (LRESULT)(inCard ? g_theme.brPanel : g_theme.brMain);
}

// ---- Window procedure ------------------------------------------------------

// Main window procedure: set up, paint, color controls, and dispatch commands.
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            const CREATESTRUCTW *cs = (const CREATESTRUCTW *)lParam;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);

            Theme_Create();
            StateOf(hwnd)->headerIcon = LoadAppIcon(cs->hInstance, HEADER_ICON_SIZE, HEADER_ICON_SIZE);
            CreateControls(hwnd);

            Settings s;
            Settings_Load(&s, StateOf(hwnd)->iniPath);
            ShowSettings(hwnd, &s);
            RefreshSyncStatus(hwnd);
            return 0;
        }
        case WM_NCHITTEST: {
            // The banner (minus the close button) drags the window.
            LRESULT hit = DefWindowProcW(hwnd, msg, wParam, lParam);
            if (hit == HTCLIENT) {
                POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
                ScreenToClient(hwnd, &pt);
                if (pt.y < HEADER_H && pt.x < CLOSE_BTN_X - 4) return HTCAPTION;
            }
            return hit;
        }
        case WM_ACTIVATE: {
            // Child controls hold focus, so remember it across deactivation.
            WindowState *st = StateOf(hwnd);
            if (LOWORD(wParam) == WA_INACTIVE) {
                st->lastFocus = GetFocus();
            } else {
                SetFocus(st->lastFocus ? st->lastFocus : GetDlgItem(hwnd, ID_BTN_LAUNCH));
            }
            return 0;
        }
        case WM_PAINT:
            PaintWindow(hwnd);
            return 0;
        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lParam;
            if (dis->CtlType == ODT_BUTTON) {
                Widgets_DrawButton(dis);
                return TRUE;
            }
            break;
        }
        case WM_CTLCOLOREDIT:
            SetTextColor((HDC)wParam, COL_TEXT_MAIN);
            SetBkColor((HDC)wParam, COL_BG_INPUT);
            return (LRESULT)g_theme.brInput;
        case WM_CTLCOLORSTATIC:
            return StaticColors(hwnd, (HDC)wParam, (HWND)lParam);
        case WM_COMMAND:
            // Re-check the manifest when the install directory field loses focus.
            if (HIWORD(wParam) == EN_KILLFOCUS && LOWORD(wParam) == ID_EDIT_DIR) {
                RefreshSyncStatus(hwnd);
                return 0;
            }
            switch (LOWORD(wParam)) {
                case IDOK:          HandleEnter(hwnd);   break;  // Enter (from IsDialogMessage)
                case IDCANCEL:                                   // Esc
                case ID_BTN_CLOSE:  DestroyWindow(hwnd); break;
                case ID_BTN_BROWSE: BrowseFolder(hwnd);  break;
                case ID_BTN_FIXNOW: SyncNow(hwnd);       break;
                case ID_BTN_LAUNCH: LaunchGame(hwnd);    break;
                case ID_BTN_SAVE:
                    SaveConfig(hwnd);
                    RefreshSyncStatus(hwnd);
                    MessageBoxW(hwnd, L"Configuration saved to wildstar-launcher.ini.",
                                L"Config Saved", MB_OK | MB_ICONINFORMATION);
                    break;
            }
            return 0;
        case WM_DESTROY:
            if (StateOf(hwnd)->headerIcon) DestroyIcon(StateOf(hwnd)->headerIcon);
            Theme_Destroy();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// Register the window class and create the centered launcher window (see main_window.h).
HWND MainWindow_Create(HINSTANCE hInst, const wchar_t *iniPath, int nShow) {
    static WindowState state;
    state.iniPath = iniPath;
    state.syncUi = SYNC_UI_ERROR;
    state.lastFocus = NULL;
    state.headerIcon = NULL;

    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = L"WildStarCommunityLauncher";
    wc.hIcon = LoadAppIcon(hInst, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON));
    if (!RegisterClassW(&wc)) return NULL;

    int x = (GetSystemMetrics(SM_CXSCREEN) - WIN_W) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - WIN_H) / 2;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"WildStar // Community Launcher",
                                WS_POPUP | WS_SYSMENU, x, y, WIN_W, WIN_H,
                                NULL, NULL, hInst, &state);
    if (!hwnd) return NULL;

    // The class icon covers large uses; the small one needs its own size.
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)LoadAppIcon(hInst, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON)));

    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);
    return hwnd;
}
