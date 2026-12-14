// main_window.c - the launcher window
//
// Creates the window and its controls, paints it, and handles every command: browse, save,
// sync and launch. Everything here is private except MainWindow_Create.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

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

/// IDs of the child controls.
enum {
    ID_EDIT_DIR = 101, ///< Install directory field.
    ID_BTN_BROWSE, ///< Opens the folder picker.
    ID_EDIT_HOST, ///< Server address field.
    ID_EDIT_LANG, ///< Language field.
    ID_EDIT_DCID, ///< Realm data center field.
    ID_LBL_STATUS, ///< Patch file status text.
    ID_BTN_FIXNOW, ///< Repairs drifted timestamps now.
    ID_CHK_AUTOSYNC, ///< Auto-sync checkbox.
    ID_BTN_SAVE, ///< Saves the settings file.
    ID_BTN_LAUNCH, ///< Starts WildStar.
    ID_BTN_CLOSE ///< Closes the window.
};

// ---- Layout ----------------------------------------------------------------

static constexpr int WIN_W = 616; ///< Window width.
static constexpr int WIN_H = 304; ///< Window height.
static constexpr int HEADER_H = 62; ///< Height of the title banner.
static constexpr int HEADER_ICON_SIZE = 48; ///< Logo in the banner's top-left corner.
static constexpr int HEADER_ICON_X = 16;
static constexpr int HEADER_ICON_Y = 7;
static constexpr int HEADER_TEXT_X = 74; ///< Banner text starts to the right of the logo.
static constexpr int CLOSE_BTN_X = 576;
static constexpr int CARD_TOP = 162; ///< Top of the recessed status panel.
static constexpr int CARD_BOTTOM = 238; ///< Bottom of the recessed status panel.
static constexpr int CARD_MARGIN = 16; ///< Gap between the panel and the window edge.

// ---- State -----------------------------------------------------------------

/// What the status label is showing; decides its color.
typedef enum {
    SYNC_UI_OK, ///< Everything in sync.
    SYNC_UI_DRIFT, ///< Some timestamps drifted.
    SYNC_UI_ERROR ///< The manifest is missing, invalid or matched nothing.
} SyncUiState;

/// Per-window state, reached through `StateOf`.
typedef struct {
    const wchar_t* iniPath; ///< The settings file.
    SyncUiState syncUi; ///< Current status color state.
    HWND lastFocus; ///< Control to refocus when the window is reactivated.
    HICON headerIcon; ///< Logo drawn in the banner.
} WindowState;

/// Loads the embedded app icon at an exact pixel size, so each use (header, taskbar, Alt+Tab) gets the
/// closest entry from the .ico instead of a scaled copy.
///
/// @param instance   The application instance.
/// @param width   Wanted width in pixels.
/// @param height  Wanted height in pixels.
/// @return The icon, or `nullptr` if it could not be loaded.
static HICON LoadAppIcon(HINSTANCE instance, const int width, const int height) {
    return (HICON)LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, width, height, LR_DEFAULTCOLOR);
}

/// Fetches the per-window state stored at creation time.
///
/// @param hwnd  The main window.
/// @return The state.
static WindowState* StateOf(HWND hwnd) {
    return (WindowState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
}

// ---- Settings <-> controls -------------------------------------------------

/// Collects the control values into a normalized Settings struct.
///
/// @param hwnd  The main window.
/// @param settings     Receives the settings.
static void ReadSettings(HWND hwnd, Settings* settings) {
    GetDlgItemTextW(hwnd, ID_EDIT_DIR, settings->installDir, MAX_PATH);
    GetDlgItemTextW(hwnd, ID_EDIT_HOST, settings->host, SETTINGS_HOST_MAX);
    GetDlgItemTextW(hwnd, ID_EDIT_LANG, settings->lang, SETTINGS_LANG_MAX);
    GetDlgItemTextW(hwnd, ID_EDIT_DCID, settings->realmDc, SETTINGS_DC_MAX);
    settings->autoSync = IsDlgButtonChecked(hwnd, ID_CHK_AUTOSYNC) == BST_CHECKED;
    Settings_Normalize(settings);
}

/// Pushes a Settings struct into the controls.
///
/// @param hwnd  The main window.
/// @param settings     The settings to show.
static void ShowSettings(HWND hwnd, const Settings* settings) {
    SetDlgItemTextW(hwnd, ID_EDIT_DIR, settings->installDir);
    SetDlgItemTextW(hwnd, ID_EDIT_HOST, settings->host);
    SetDlgItemTextW(hwnd, ID_EDIT_LANG, settings->lang);
    SetDlgItemTextW(hwnd, ID_EDIT_DCID, settings->realmDc);
    CheckDlgButton(hwnd, ID_CHK_AUTOSYNC, settings->autoSync ? BST_CHECKED : BST_UNCHECKED);
}

// ---- Sync status -----------------------------------------------------------

/// Re-checks the manifest for the entered directory and updates the status label and its color state.
///
/// @param hwnd  The main window.
static void RefreshSyncStatus(HWND hwnd) {
    WindowState* st = StateOf(hwnd);
    wchar_t dir[MAX_PATH], text[256];
    GetDlgItemTextW(hwnd, ID_EDIT_DIR, dir, MAX_PATH);

    const PatchIndexResult result = PatchIndex_Check(dir, false);
    if (result.status == PATCH_INDEX_MISSING) {
        st->syncUi = SYNC_UI_ERROR;
        swprintf(text, 256, L"Patch.index NOT FOUND IN DIRECTORY");
    }
    else if (result.status == PATCH_INDEX_INVALID) {
        st->syncUi = SYNC_UI_ERROR;
        swprintf(text, 256, L"Patch.index IS INVALID OR UNSUPPORTED");
    }
    else if (result.checked == 0) {
        st->syncUi = SYNC_UI_ERROR;
        swprintf(text, 256, L"NO MATCHING PATCH FILES FOUND");
    }
    else if (result.drifted == 0) {
        st->syncUi = SYNC_UI_OK;
        swprintf(text, 256, L"IN SYNC  (%d PATCH FILES CHECKED)", result.checked);
    }
    else {
        st->syncUi = SYNC_UI_DRIFT;
        swprintf(text, 256, L"DRIFT DETECTED: %d OF %d FILES > 2S", result.drifted, result.checked);
    }

    HWND label = GetDlgItem(hwnd, ID_LBL_STATUS);
    SetWindowTextW(label, text);
    InvalidateRect(label, nullptr, TRUE);
}

/// Repairs drifted timestamps on demand and reports the outcome in a message box.
///
/// @param hwnd  The main window.
static void SyncNow(HWND hwnd) {
    wchar_t dir[MAX_PATH], msg[256];
    GetDlgItemTextW(hwnd, ID_EDIT_DIR, dir, MAX_PATH);
    const PatchIndexResult result = PatchIndex_Check(dir, true);
    RefreshSyncStatus(hwnd);

    if (result.status != PATCH_INDEX_OK) {
        MessageBoxW(hwnd, result.status == PATCH_INDEX_MISSING
                              ? L"Could not read Patch\\Patch.index in the selected folder."
                              : L"Patch\\Patch.index has an unsupported layout.",
                    L"Manifest Error", MB_OK | MB_ICONWARNING);
    }
    else if (result.drifted == 0) {
        MessageBoxW(hwnd, L"All Patch\\*.index files already match their Patch.index manifest timestamps (within 2s).",
                    L"Manifest Verified", MB_OK | MB_ICONINFORMATION);
    }
    else if (result.fixed == result.drifted) {
        swprintf(msg, 256, L"Synced %d out-of-sync Patch\\*.index file(s) to their Patch.index manifest timestamps.",
                 result.fixed);
        MessageBoxW(hwnd, msg, L"Manifest Synced", MB_OK | MB_ICONINFORMATION);
    }
    else {
        swprintf(msg, 256,
                 L"Synced %d of %d out-of-sync file(s). The rest could not be written (read-only or in use?).",
                 result.fixed, result.drifted);
        MessageBoxW(hwnd, msg, L"Manifest Partially Synced", MB_OK | MB_ICONWARNING);
    }
}

// ---- Command handlers ------------------------------------------------------

/// Normalizes the form, shows the normalized values and writes them to the INI file.
///
/// @param hwnd  The main window.
static void SaveConfig(HWND hwnd) {
    Settings s;
    ReadSettings(hwnd, &s);
    ShowSettings(hwnd, &s); // reflect normalization
    if (!Settings_Save(&s, StateOf(hwnd)->iniPath)) {
        MessageBoxW(hwnd, L"Could not write wildstar-launcher.ini. Is the folder writable?",
                    L"Config Error", MB_OK | MB_ICONWARNING);
    }
}

/// Lets the user pick the install folder, normalizes it and refreshes the sync status.
///
/// @param hwnd  The main window.
static void BrowseFolder(HWND hwnd) {
    BROWSEINFOW bi = {0};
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

/// Validates and saves the settings, optionally syncs timestamps, starts WildStar, then exits when it does.
///
/// @param hwnd  The main window.
static void LaunchGame(HWND hwnd) {
    Settings s;
    ReadSettings(hwnd, &s);
    ShowSettings(hwnd, &s);

    const wchar_t* problem = Settings_Validate(&s);
    if (problem) {
        MessageBoxW(hwnd, problem, L"Invalid Settings", MB_OK | MB_ICONWARNING);
        return;
    }
    // a failed save must not stop the launch
    Settings_Save(&s, StateOf(hwnd)->iniPath);

    if (s.autoSync) {
        PatchIndex_Check(s.installDir, true);
        RefreshSyncStatus(hwnd);
    }

    HANDLE process;
    if (!Launcher_Start(&s, &process)) {
        wchar_t exe[MAX_PATH] = L"", err[MAX_PATH + 128];
        // best effort: the path only makes the message more helpful, and stays empty if it did not fit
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

/// Handles Enter pressed somewhere in the window: activates the focused push button, or launches when
/// focus is on a text field or checkbox.
///
/// @param hwnd  The main window.
static void HandleEnter(HWND hwnd) {
    HWND focus = GetFocus();
    if (focus && GetParent(focus) == hwnd &&
        (GetWindowLongPtrW(focus, GWL_STYLE) & BS_TYPEMASK) == BS_OWNERDRAW) {
        SendMessageW(focus, BM_CLICK, 0, 0);
    }
    else {
        LaunchGame(hwnd);
    }
}

// ---- Control creation ------------------------------------------------------

/// Creates a static label with the label font.
///
/// @param parent  The main window.
/// @param text    The label text.
/// @param controlId      Control ID, or 0 for a plain label.
/// @param left       Left edge.
/// @param top       Top edge.
/// @param width       Width.
/// @param height       Height.
/// @return The label.
static HWND AddLabel(HWND parent, const wchar_t* text, const int controlId, const int left, const int top,
                     const int width, const int height) {
    HWND label = CreateWindowW(L"STATIC", text, WS_VISIBLE | WS_CHILD, left, top, width, height,
                               parent, (HMENU)(INT_PTR)controlId, nullptr, nullptr);
    SendMessageW(label, WM_SETFONT, (WPARAM)g_theme.fontLabel, TRUE);
    return label;
}

/// Creates a themed single-line edit control limited to `maxChars - 1` characters.
///
/// @param parent    The main window.
/// @param controlId        Control ID.
/// @param left         Left edge.
/// @param top         Top edge.
/// @param width         Width.
/// @param height         Height.
/// @param style     Extra edit styles, e.g. `ES_CENTER`.
/// @param maxChars  Size of the backing buffer, in characters, including the terminator.
/// @return The edit control.
static HWND AddEdit(HWND parent, const int controlId, const int left, const int top, const int width, const int height,
                    const DWORD style, const int maxChars) {
    HWND edit = CreateWindowW(L"EDIT", L"", WS_VISIBLE | WS_CHILD | WS_TABSTOP | style, left, top, width, height,
                              parent, (HMENU)(INT_PTR)controlId, nullptr, nullptr);
    SendMessageW(edit, WM_SETFONT, (WPARAM)g_theme.fontInput, TRUE);
    SendMessageW(edit, EM_LIMITTEXT, (WPARAM)(maxChars - 1), 0);
    Widgets_StyleEdit(edit);
    return edit;
}

/// Creates an owner-drawn button of the given kind.
///
/// @param parent  The main window.
/// @param text    The caption.
/// @param controlId      Control ID.
/// @param left       Left edge.
/// @param top       Top edge.
/// @param width       Width.
/// @param height       Height.
/// @param kind    Its look.
/// @return The button.
static HWND AddButton(HWND parent, const wchar_t* text, const int controlId, const int left, const int top,
                      const int width, const int height,
                      const ButtonKind kind) {
    // The close button stays out of the tab order; Esc closes the window instead.
    DWORD tabStop = (kind == BUTTON_CLOSE) ? 0 : WS_TABSTOP;
    HWND button = CreateWindowW(L"BUTTON", text, WS_VISIBLE | WS_CHILD | BS_OWNERDRAW | tabStop, left, top, width,
                                height,
                                parent, (HMENU)(INT_PTR)controlId, nullptr, nullptr);
    Widgets_StyleButton(button, kind);
    return button;
}

/// Creates every child control at its fixed position, row by row.
///
/// @param hwnd  The main window.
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
                             hwnd, (HMENU)ID_CHK_AUTOSYNC, nullptr, nullptr);
    SendMessageW(chk, WM_SETFONT, (WPARAM)g_theme.fontSub, TRUE);

    // Row 5: actions
    AddButton(hwnd, L"SAVE CONFIG", ID_BTN_SAVE, 304, 250, 122, 34, BUTTON_SECONDARY);
    AddButton(hwnd, L"LAUNCH WILDSTAR", ID_BTN_LAUNCH, 438, 250, 154, 34, BUTTON_PRIMARY);
}

// ---- Painting --------------------------------------------------------------

/// Paints the title banner, logo, accent bar and header text.
///
/// @param hdc     The device context.
/// @param client  The client rectangle.
/// @param logo    The logo icon, or `nullptr`.
static void PaintHeader(HDC hdc, const RECT* client, HICON logo) {
    const RECT hdr = {1, 1, client->right - 1, HEADER_H};
    HBRUSH hb = CreateSolidBrush(COL_BG_HEADER);
    FillRect(hdc, &hdr, hb);
    DeleteObject(hb);

    if (logo) {
        DrawIconEx(hdc, HEADER_ICON_X, HEADER_ICON_Y, logo, HEADER_ICON_SIZE, HEADER_ICON_SIZE, 0, nullptr, DI_NORMAL);
    }

    // Cyan accent bar with a gold segment below the header.
    HPEN cyan = CreatePen(PS_SOLID, 2, COL_CYAN);
    HPEN oldPen = (HPEN)SelectObject(hdc, cyan);
    MoveToEx(hdc, 1, HEADER_H, nullptr);
    LineTo(hdc, client->right - 1, HEADER_H);
    DeleteObject(cyan);

    HPEN gold = CreatePen(PS_SOLID, 2, COL_GOLD);
    SelectObject(hdc, gold);
    MoveToEx(hdc, HEADER_TEXT_X, HEADER_H, nullptr);
    LineTo(hdc, HEADER_TEXT_X + 106, HEADER_H);
    SelectObject(hdc, oldPen);
    DeleteObject(gold);

    SetBkMode(hdc, TRANSPARENT);
    HFONT oldFont = (HFONT)SelectObject(hdc, g_theme.fontTitle);
    SetTextColor(hdc, COL_TEXT_MAIN);
    RECT title = {.left = HEADER_TEXT_X, .top = 10, .right = CLOSE_BTN_X - 11, .bottom = 36};
    DrawTextW(hdc, L"WILDSTAR", -1, &title, DT_LEFT | DT_SINGLELINE);

    SetTextColor(hdc, COL_CYAN);
    RECT tag = {.left = HEADER_TEXT_X + 114, .top = 10, .right = CLOSE_BTN_X - 11, .bottom = 36};
    DrawTextW(hdc, L"// COMMUNITY LAUNCHER", -1, &tag, DT_LEFT | DT_SINGLELINE);

    SelectObject(hdc, g_theme.fontSub);
    SetTextColor(hdc, COL_TEXT_MUTED);
    RECT sub = {.left = HEADER_TEXT_X + 1, .top = 37, .right = CLOSE_BTN_X - 11, .bottom = 55};
    DrawTextW(hdc, L"PRIVATE SERVER LAUNCHER & PATCH MANIFEST SYNC", -1, &sub,
              DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, oldFont);
}

/// Paints the background, header, status card and outer border.
///
/// @param hwnd  The main window.
static void PaintWindow(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT client;
    GetClientRect(hwnd, &client);

    FillRect(hdc, &client, g_theme.brMain);
    PaintHeader(hdc, &client, StateOf(hwnd)->headerIcon);

    const RECT card = {.left = CARD_MARGIN, .top = CARD_TOP, .right = client.right - CARD_MARGIN, .bottom = CARD_BOTTOM};
    FillRect(hdc, &card, g_theme.brPanel);
    Widgets_DrawFramedBox(hdc, card, COL_CYAN_DIM);

    Widgets_DrawFramedBox(hdc, client, COL_CYAN);
    EndPaint(hwnd, &ps);
}

/// Chooses colors for a static control: those inside the status card sit on the panel color, others on the
/// window color.
///
/// @param hwnd  The main window.
/// @param hdc   The control's device context.
/// @param control  The static control.
/// @return The background brush.
static LRESULT StaticColors(HWND hwnd, HDC hdc, HWND control) {
    const int id = GetDlgCtrlID(control);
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
    GetWindowRect(control, &rc);
    MapWindowPoints(HWND_DESKTOP, hwnd, (LPPOINT)&rc, 2);
    const bool inCard = rc.top >= CARD_TOP && rc.bottom <= CARD_BOTTOM;
    return (LRESULT)(inCard ? g_theme.brPanel : g_theme.brMain);
}

// ---- Window procedure ------------------------------------------------------

/// Main window procedure: sets up, paints, colors controls and dispatches commands.
///
/// @param hwnd    The main window.
/// @param msg     The message.
/// @param wParam  Message data.
/// @param lParam  Message data.
/// @return The message result.
static LRESULT CALLBACK WndProc(HWND hwnd, const UINT msg, const WPARAM wParam, const LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        const CREATESTRUCTW* cs = (const CREATESTRUCTW*)lParam;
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
        const LRESULT hit = DefWindowProcW(hwnd, msg, wParam, lParam);
        if (hit == HTCLIENT) {
            POINT pt = {.x = (short)LOWORD(lParam), .y = (short)HIWORD(lParam)};
            ScreenToClient(hwnd, &pt);
            if (pt.y < HEADER_H && pt.x < CLOSE_BTN_X - 4) return HTCAPTION;
        }
        return hit;
    }
    case WM_ACTIVATE: {
        // Child controls hold focus, so remember it across deactivation.
        WindowState* st = StateOf(hwnd);
        if (LOWORD(wParam) == WA_INACTIVE) {
            st->lastFocus = GetFocus();
        }
        else {
            SetFocus(st->lastFocus ? st->lastFocus : GetDlgItem(hwnd, ID_BTN_LAUNCH));
        }
        return 0;
    }
    case WM_PAINT:
        PaintWindow(hwnd);
        return 0;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT* dis = (const DRAWITEMSTRUCT*)lParam;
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
        case IDOK: HandleEnter(hwnd);
            break; // Enter (from IsDialogMessage)
        case IDCANCEL: // Esc
        case ID_BTN_CLOSE: DestroyWindow(hwnd);
            break;
        case ID_BTN_BROWSE: BrowseFolder(hwnd);
            break;
        case ID_BTN_FIXNOW: SyncNow(hwnd);
            break;
        case ID_BTN_LAUNCH: LaunchGame(hwnd);
            break;
        case ID_BTN_SAVE:
            SaveConfig(hwnd);
            RefreshSyncStatus(hwnd);
            MessageBoxW(hwnd, L"Configuration saved to wildstar-launcher.ini.",
                        L"Config Saved", MB_OK | MB_ICONINFORMATION);
            break;
        default: ;
        }
        return 0;
    case WM_DESTROY:
        if (StateOf(hwnd)->headerIcon) DestroyIcon(StateOf(hwnd)->headerIcon);
        Theme_Destroy();
        PostQuitMessage(0);
        return 0;
    default: ;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

/// Fills in the window state, registers the class and creates the window at the center of the screen.
HWND MainWindow_Create(HINSTANCE instance, const wchar_t* iniPath, int showCommand) {
    static WindowState state;
    state.iniPath = iniPath;
    state.syncUi = SYNC_UI_ERROR;
    state.lastFocus = nullptr;
    state.headerIcon = nullptr;

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"WildStarCommunityLauncher";
    wc.hIcon = LoadAppIcon(instance, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON));
    if (!RegisterClassW(&wc)) return nullptr;

    const int x = (GetSystemMetrics(SM_CXSCREEN) - WIN_W) / 2;
    const int y = (GetSystemMetrics(SM_CYSCREEN) - WIN_H) / 2;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"WildStar // Community Launcher",
                                WS_POPUP | WS_SYSMENU, x, y, WIN_W, WIN_H,
                                nullptr, nullptr, instance, &state);
    if (!hwnd) return nullptr;

    // The class icon covers large uses; the small one needs its own size.
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL,
                 (LPARAM)LoadAppIcon(instance, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON)));

    ShowWindow(hwnd, showCommand);
    UpdateWindow(hwnd);
    return hwnd;
}
