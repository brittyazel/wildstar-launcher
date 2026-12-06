#include "wildstar-launcher.h"

#include <shlobj.h>
#include <wchar.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static wchar_t g_iniPath[MAX_PATH];
static HBRUSH g_hBrMain = NULL;
static HBRUSH g_hBrPanel = NULL;
static HBRUSH g_hBrInput = NULL;
static HFONT g_hFontTitle = NULL;
static HFONT g_hFontSub = NULL;
static HFONT g_hFontLabel = NULL;
static HFONT g_hFontInput = NULL;
static HFONT g_hFontBtn = NULL;
static int g_syncState = 0;
static int g_hoverBtnId = 0;

// Convert a Win32 FILETIME into the single 64-bit tick value used for comparisons.
static ULONGLONG FileTimeToU64(const FILETIME *ft) {
    ULARGE_INTEGER uli;
    uli.LowPart = ft->dwLowDateTime;
    uli.HighPart = ft->dwHighDateTime;
    return uli.QuadPart;
}

// Split a 64-bit timestamp into the two 32-bit fields required by Win32 FILETIME.
static FILETIME U64ToFileTime(ULONGLONG ticks) {
    FILETIME ft;
    ft.dwLowDateTime = (DWORD)(ticks & 0xFFFFFFFFULL);
    ft.dwHighDateTime = (DWORD)(ticks >> 32);
    return ft;
}

// Accept a Client64, Patch, or install-root path and normalize it to the install root.
// Forward slashes are converted, trailing separators are removed, and one known
// subdirectory name is stripped from the end.
static void NormalizeWildStarRoot(const wchar_t *rawDir, wchar_t *outRoot, size_t outLen) {
    wcsncpy(outRoot, rawDir, outLen - 1);
    outRoot[outLen - 1] = L'\0';

    for (size_t i = 0; outRoot[i]; i++) {
        if (outRoot[i] == L'/') outRoot[i] = L'\\';
    }

    size_t len = wcslen(outRoot);
    while (len > 0 && outRoot[len - 1] == L'\\') {
        outRoot[--len] = L'\0';
    }

    if (len >= 9 && _wcsicmp(outRoot + len - 9, L"\\Client64") == 0) {
        outRoot[len - 9] = L'\0';
    } else if (len >= 6 && _wcsicmp(outRoot + len - 6, L"\\Patch") == 0) {
        outRoot[len - 6] = L'\0';
    }
}

// Read the Patch.index binary manifest and compare or repair matching *.index files.
// Returns -1 for a missing/unreadable manifest, -2 for an invalid manifest layout,
// or the number of files whose timestamp differs by more than two seconds.
static int CheckOrSyncPatchTimestamps(const wchar_t *rawDir, BOOL applyFix, int *outTotalChecked) {
    wchar_t baseDir[MAX_PATH];
    NormalizeWildStarRoot(rawDir, baseDir, MAX_PATH);
    if (outTotalChecked) *outTotalChecked = 0;

    wchar_t masterIdx[MAX_PATH];
    swprintf(masterIdx, MAX_PATH, L"%ls\\Patch\\Patch.index", baseDir);

    HANDLE hMaster = CreateFileW(masterIdx, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 NULL, OPEN_EXISTING, 0, NULL);
    if (hMaster == INVALID_HANDLE_VALUE) {
        return -1;
    }

    LARGE_INTEGER fileSizeLi;
    if (!GetFileSizeEx(hMaster, &fileSizeLi) || fileSizeLi.QuadPart < 0x230 || fileSizeLi.QuadPart > 64 * 1024 * 1024) {
        CloseHandle(hMaster);
        return -1;
    }

    size_t bufSize = (size_t)fileSizeLi.QuadPart;
    uint8_t *d = (uint8_t *)malloc(bufSize);
    if (!d) {
        CloseHandle(hMaster);
        return -1;
    }

    DWORD bytesRead = 0;
    BOOL readOk = ReadFile(hMaster, d, (DWORD)bufSize, &bytesRead, NULL);
    CloseHandle(hMaster);
    if (!readOk || bytesRead != bufSize) {
        free(d);
        return -1;
    }

    // Patch.index stores a table offset/count and the asset-index entry offset
    // at fixed positions near the beginning of the binary file.
    uint64_t table = *(uint64_t *)(d + 0x218);
    uint64_t count = *(uint64_t *)(d + 0x220);
    uint64_t aidx  = *(uint64_t *)(d + 0x228);

    if (aidx >= count || table + count * 16 > bufSize) {
        free(d);
        return -2;
    }

    // Resolve the asset-index entry, then use its root block index to locate
    // the directory/file table for Patch\*.index entries.
    uint64_t a = *(uint64_t *)(d + table + 16 * aidx);
    if (a + 16 > bufSize) {
        free(d);
        return -2;
    }

    uint32_t rootBlockIdx = *(uint32_t *)(d + a + 12);
    if (rootBlockIdx >= count) {
        free(d);
        return -2;
    }

    uint64_t root = *(uint64_t *)(d + table + 16 * rootBlockIdx);
    if (root + 8 > bufSize) {
        free(d);
        return -2;
    }

    // A root block begins with directory and file counts, followed by directory
    // entries, file metadata entries, and finally the filename string table.
    uint32_t ndirs  = *(uint32_t *)(d + root);
    uint32_t nfiles = *(uint32_t *)(d + root + 4);
    uint64_t ent    = root + 8 + 8ULL * ndirs;
    uint64_t names  = ent + 56ULL * nfiles;

    if (names > bufSize) {
        free(d);
        return -2;
    }

    int outOfSyncCount = 0;
    int totalCount = 0;

    // Each manifest record contains its filename offset, expected timestamp,
    // and expected size. Skip entries that cannot be safely resolved or whose
    // local file size differs, since a timestamp-only check would be misleading.
    for (uint32_t i = 0; i < nfiles; i++) {
        uint64_t o = ent + 56ULL * i;
        uint32_t nameOff   = *(uint32_t *)(d + o);
        uint64_t wantFtime = *(uint64_t *)(d + o + 8);
        uint64_t wantSize  = *(uint64_t *)(d + o + 16);

        if (names + nameOff >= bufSize) continue;

        const char *ansiName = (const char *)(d + names + nameOff);
        size_t maxNameLen = bufSize - (size_t)(names + nameOff);
        size_t actualLen = strnlen(ansiName, maxNameLen);
        if (actualLen == maxNameLen) continue;

        wchar_t wName[MAX_PATH];
        MultiByteToWideChar(CP_ACP, 0, ansiName, -1, wName, MAX_PATH);

        wchar_t target[MAX_PATH];
        swprintf(target, MAX_PATH, L"%ls\\Patch\\%ls", baseDir, wName);

        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (!GetFileAttributesExW(target, GetFileExInfoStandard, &fad)) continue;
        if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;

        ULONGLONG actualSize = ((ULONGLONG)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
        if (actualSize != wantSize) continue;

        totalCount++;
        ULONGLONG actualFtime = FileTimeToU64(&fad.ftLastWriteTime);
        ULONGLONG diff = (wantFtime >= actualFtime)
                         ? (wantFtime - actualFtime)
                         : (actualFtime - wantFtime);

        // Allow normal filesystem timestamp granularity; only changes above two
        // seconds are considered drift, and applyFix writes back the manifest value.
        if (diff > TWO_SECONDS_TICKS) {
            outOfSyncCount++;
            if (applyFix) {
                HANDLE hFile = CreateFileW(target, FILE_WRITE_ATTRIBUTES,
                                           FILE_SHARE_READ | FILE_SHARE_WRITE,
                                           NULL, OPEN_EXISTING, 0, NULL);
                if (hFile != INVALID_HANDLE_VALUE) {
                    FILETIME ftWant = U64ToFileTime(wantFtime);
                    SetFileTime(hFile, NULL, NULL, &ftWant);
                    CloseHandle(hFile);
                }
            }
        }
    }

    free(d);
    if (outTotalChecked) *outTotalChecked = totalCount;
    return outOfSyncCount;
}

// Check the selected install directory and update the status label and state
// used to choose the status text color.
static void RefreshSyncStatus(HWND hwnd) {
    wchar_t dir[MAX_PATH], statusBuf[256];
    GetDlgItemTextW(hwnd, ID_EDIT_DIR, dir, MAX_PATH);

    int total = 0;
    int driftCount = CheckOrSyncPatchTimestamps(dir, FALSE, &total);

    if (driftCount == -1) {
        g_syncState = -1;
        swprintf(statusBuf, 256, L"PATCH.INDEX NOT FOUND IN DIRECTORY");
    } else if (driftCount == -2 || total == 0) {
        g_syncState = -1;
        swprintf(statusBuf, 256, L"NO MANIFEST ENTRIES IN PATCH\\");
    } else if (driftCount == 0) {
        g_syncState = 0;
        swprintf(statusBuf, 256, L"IN SYNC  (%d ARCHIVES VERIFIED)", total);
    } else {
        g_syncState = 1;
        swprintf(statusBuf, 256, L"DRIFT DETECTED: %d OF %d FILES > 2S", driftCount, total);
    }

    HWND hStatus = GetDlgItem(hwnd, ID_LBL_STATUS);
    SetWindowTextW(hStatus, statusBuf);
    InvalidateRect(hStatus, NULL, TRUE);
}

// Load launcher settings and restore defaults for values missing from the INI file.
static void LoadConfig(HWND hwnd) {
    wchar_t dir[MAX_PATH], host[128], lang[16], dcid[16];
    GetPrivateProfileStringW(L"WildStar", L"InstallDir", L"C:\\Program Files (x86)\\NCSOFT\\WildStar", dir, MAX_PATH, g_iniPath);
    GetPrivateProfileStringW(L"WildStar", L"Host", L"bezgelor.com", host, 128, g_iniPath);
    GetPrivateProfileStringW(L"WildStar", L"Lang", L"en", lang, 16, g_iniPath);
    GetPrivateProfileStringW(L"WildStar", L"RealmDC", L"9", dcid, 16, g_iniPath);
    int autoSync = GetPrivateProfileIntW(L"WildStar", L"AutoSyncIndex", 1, g_iniPath);

    SetDlgItemTextW(hwnd, ID_EDIT_DIR, dir);
    SetDlgItemTextW(hwnd, ID_EDIT_HOST, host);
    SetDlgItemTextW(hwnd, ID_EDIT_LANG, lang);
    SetDlgItemTextW(hwnd, ID_EDIT_DCID, dcid);
    CheckDlgButton(hwnd, ID_CHK_AUTOSYNC, autoSync ? BST_CHECKED : BST_UNCHECKED);
    RefreshSyncStatus(hwnd);
}

// Normalize the install path and persist all current controls to the launcher INI.
static void SaveConfig(HWND hwnd) {
    wchar_t rawDir[MAX_PATH], dir[MAX_PATH], host[128], lang[16], dcid[16];
    GetDlgItemTextW(hwnd, ID_EDIT_DIR, rawDir, MAX_PATH);
    NormalizeWildStarRoot(rawDir, dir, MAX_PATH);
    SetDlgItemTextW(hwnd, ID_EDIT_DIR, dir);

    GetDlgItemTextW(hwnd, ID_EDIT_HOST, host, 128);
    GetDlgItemTextW(hwnd, ID_EDIT_LANG, lang, 16);
    GetDlgItemTextW(hwnd, ID_EDIT_DCID, dcid, 16);
    BOOL autoSync = (IsDlgButtonChecked(hwnd, ID_CHK_AUTOSYNC) == BST_CHECKED);

    WritePrivateProfileStringW(L"WildStar", L"InstallDir", dir, g_iniPath);
    WritePrivateProfileStringW(L"WildStar", L"Host", host, g_iniPath);
    WritePrivateProfileStringW(L"WildStar", L"Lang", lang, g_iniPath);
    WritePrivateProfileStringW(L"WildStar", L"RealmDC", dcid, g_iniPath);
    WritePrivateProfileStringW(L"WildStar", L"AutoSyncIndex", autoSync ? L"1" : L"0", g_iniPath);
}

// Open the Windows folder browser and update the install path from the chosen folder.
static void BrowseFolder(HWND hwnd) {
    BROWSEINFOW bi = { 0 };
    bi.hwndOwner = hwnd;
    bi.lpszTitle = L"Select your WildStar folder (containing Client64 and Patch):";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        wchar_t path[MAX_PATH], root[MAX_PATH];
        if (SHGetPathFromIDListW(pidl, path)) {
            NormalizeWildStarRoot(path, root, MAX_PATH);
            SetDlgItemTextW(hwnd, ID_EDIT_DIR, root);
            RefreshSyncStatus(hwnd);
        }
        CoTaskMemFree(pidl);
    }
}

// Save settings, optionally repair manifest timestamps, and start WildStar with the
// configured authentication, locale, patcher, and realm parameters.
static void LaunchGame(HWND hwnd) {
    SaveConfig(hwnd);

    wchar_t dir[MAX_PATH], host[128], lang[16], dcid[16];
    GetDlgItemTextW(hwnd, ID_EDIT_DIR, dir, MAX_PATH);
    GetDlgItemTextW(hwnd, ID_EDIT_HOST, host, 128);
    GetDlgItemTextW(hwnd, ID_EDIT_LANG, lang, 16);
    GetDlgItemTextW(hwnd, ID_EDIT_DCID, dcid, 16);

    if (IsDlgButtonChecked(hwnd, ID_CHK_AUTOSYNC) == BST_CHECKED) {
        int total = 0;
        CheckOrSyncPatchTimestamps(dir, TRUE, &total);
        RefreshSyncStatus(hwnd);
    }

    wchar_t exePath[MAX_PATH], workDir[MAX_PATH], cmdLine[1024];
    swprintf(workDir, MAX_PATH, L"%ls\\Client64", dir);
    swprintf(exePath, MAX_PATH, L"%ls\\Client64\\WildStar64.exe", dir);
    swprintf(cmdLine, 1024,
             L"/auth %ls /authNc %ls /lang %ls /patcher %ls /SettingsKey WildStar /realmDataCenterId %ls",
             host, host, lang, host, dcid);

    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = { 0 };

    if (!CreateProcessW(exePath, cmdLine, NULL, NULL, FALSE, 0, NULL, workDir, &si, &pi)) {
        wchar_t err[512];
        swprintf(err, 512, L"Failed to launch:\n%ls\n\nError code: %lu", exePath, GetLastError());
        MessageBoxW(hwnd, err, L"WildStar Launcher Error", MB_ICONERROR);
        return;
    }

    ShowWindow(hwnd, SW_HIDE);
    WaitForSingleObject(pi.hProcess, INFINITE);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    PostQuitMessage(0);
}

// Owner-draw a launcher button, choosing colors and borders for press, hover,
// primary-action, close, and minimize states.
static void DrawSciFiButton(const DRAWITEMSTRUCT *dis) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int id = (int)dis->CtlID;
    BOOL isPrimary = (id == ID_BTN_LAUNCH);
    BOOL isClose   = (id == ID_BTN_CLOSE);
    BOOL isMin     = (id == ID_BTN_MIN);
    BOOL isPressed = (dis->itemState & ODS_SELECTED) != 0;
    BOOL isHover   = (g_hoverBtnId == id);

    COLORREF bgCol, borderCol, textCol;
    if (isClose) {
        bgCol = isPressed ? RGB(180, 40, 45) : (isHover ? COL_STATUS_ERR : COL_BG_HEADER);
        borderCol = isHover ? COL_STATUS_ERR : COL_CYAN_DIM;
        textCol = isHover ? COL_TEXT_MAIN : COL_TEXT_MUTED;
    } else if (isMin) {
        bgCol = isPressed ? RGB(30, 44, 66) : (isHover ? RGB(26, 39, 58) : COL_BG_HEADER);
        borderCol = isHover ? COL_CYAN : COL_CYAN_DIM;
        textCol = isHover ? COL_CYAN : COL_TEXT_MUTED;
    } else if (isPrimary) {
        bgCol = isPressed ? RGB(0, 130, 165) : (isHover ? COL_CYAN_HOVER : COL_CYAN_BTN);
        borderCol = COL_CYAN;
        textCol = COL_TEXT_DARK;
    } else {
        bgCol = isPressed ? RGB(30, 44, 66) : (isHover ? RGB(26, 39, 58) : COL_BG_PANEL);
        borderCol = isHover ? COL_CYAN : COL_CYAN_DIM;
        textCol = isHover ? COL_CYAN : COL_TEXT_MAIN;
    }

    HBRUSH hBg = CreateSolidBrush(bgCol);
    FillRect(hdc, &rc, hBg);
    DeleteObject(hBg);

    HPEN hPen = CreatePen(PS_SOLID, isPrimary ? 2 : 1, borderCol);
    HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
    HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);

    if (isPrimary) {
        HPEN hGold = CreatePen(PS_SOLID, 2, COL_GOLD);
        SelectObject(hdc, hGold);
        MoveToEx(hdc, rc.left + 1, rc.top + 8, NULL);
        LineTo(hdc, rc.left + 1, rc.top + 1);
        LineTo(hdc, rc.left + 8, rc.top + 1);
        MoveToEx(hdc, rc.right - 9, rc.bottom - 2, NULL);
        LineTo(hdc, rc.right - 2, rc.bottom - 2);
        LineTo(hdc, rc.right - 2, rc.bottom - 9);
        SelectObject(hdc, hPen);
        DeleteObject(hGold);
    }

    SelectObject(hdc, hOldPen);
    SelectObject(hdc, hOldBr);
    DeleteObject(hPen);

    wchar_t text[64];
    GetWindowTextW(dis->hwndItem, text, 64);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, textCol);
    HFONT hOldFont = (HFONT)SelectObject(hdc, g_hFontBtn);
    if (isPressed) OffsetRect(&rc, 1, 1);
    DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, hOldFont);
}

// Draw a single-pixel rectangular frame without filling its interior.
static void DrawFramedBox(HDC hdc, RECT rc, COLORREF borderCol) {
    HPEN hPen = CreatePen(PS_SOLID, 1, borderCol);
    HPEN hOld = (HPEN)SelectObject(hdc, hPen);
    HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    SelectObject(hdc, hOld);
    SelectObject(hdc, hOldBr);
    DeleteObject(hPen);
}

static WNDPROC g_origBtnProc = NULL;
// Subclass owner-drawn buttons to track mouse hover and clear hover state when
// the pointer leaves, because WM_MOUSEMOVE alone is not sufficient for custom borders.
static LRESULT CALLBACK BtnSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    int id = GetDlgCtrlID(hwnd);
    if (msg == WM_MOUSEMOVE) {
        if (g_hoverBtnId != id) {
            int prevId = g_hoverBtnId;
            g_hoverBtnId = id;
            if (prevId != 0) {
                HWND hPrev = GetDlgItem(GetParent(hwnd), prevId);
                if (hPrev) InvalidateRect(hPrev, NULL, FALSE);
            }
            InvalidateRect(hwnd, NULL, FALSE);
            SetTimer(hwnd, 1, 60, NULL);
        }
    } else if (msg == WM_TIMER && wParam == 1) {
        POINT pt;
        GetCursorPos(&pt);
        if (WindowFromPoint(pt) != hwnd) {
            KillTimer(hwnd, 1);
            if (g_hoverBtnId == id) {
                g_hoverBtnId = 0;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
    } else if (msg == WM_MOUSELEAVE) {
        KillTimer(hwnd, 1);
        if (g_hoverBtnId == id) {
            g_hoverBtnId = 0;
            InvalidateRect(hwnd, NULL, FALSE);
        }
    }
    return CallWindowProcW(g_origBtnProc, hwnd, msg, wParam, lParam);
}

static WNDPROC g_origEditProc = NULL;
// Subclass edit controls to add vertical text padding and custom focus-aware borders
// outside the standard edit-control text rendering area.
static LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCALCSIZE && wParam == TRUE) {
        NCCALCSIZE_PARAMS *ncp = (NCCALCSIZE_PARAMS *)lParam;
        // 26px total height: 5px top/bottom padding centers the 14px Consolas font vertically
        ncp->rgrc[0].left   += 6;
        ncp->rgrc[0].right  -= 6;
        ncp->rgrc[0].top    += 5;
        ncp->rgrc[0].bottom -= 5;
        return 0;
    } else if (msg == WM_NCPAINT) {
        HDC hdc = GetWindowDC(hwnd);
        RECT rc;
        GetWindowRect(hwnd, &rc);
        OffsetRect(&rc, -rc.left, -rc.top);

        HBRUSH hBg = CreateSolidBrush(COL_BG_INPUT);
        FillRect(hdc, &rc, hBg);
        DeleteObject(hBg);

        BOOL focused = (GetFocus() == hwnd);
        DrawFramedBox(hdc, rc, focused ? COL_CYAN : COL_CYAN_DIM);
        ReleaseDC(hwnd, hdc);
        return 0;
    } else if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        LRESULT res = CallWindowProcW(g_origEditProc, hwnd, msg, wParam, lParam);
        RedrawWindow(hwnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
        return res;
    }
    return CallWindowProcW(g_origEditProc, hwnd, msg, wParam, lParam);
}

// Main window procedure: create controls, paint the custom frame, dispatch commands,
// and release application resources when the popup window is destroyed.
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_hBrMain  = CreateSolidBrush(COL_BG_MAIN);
            g_hBrPanel = CreateSolidBrush(COL_BG_PANEL);
            g_hBrInput = CreateSolidBrush(COL_BG_INPUT);

            g_hFontTitle = CreateFontW(22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                       FF_SWISS, L"Segoe UI");
            g_hFontSub   = CreateFontW(12, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                       FF_SWISS, L"Segoe UI");
            g_hFontLabel = CreateFontW(13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                       FF_SWISS, L"Segoe UI");
            g_hFontInput = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                       FF_MODERN, L"Consolas");
            g_hFontBtn   = CreateFontW(13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                       FF_SWISS, L"Segoe UI");

            // Custom Titlebar Window Controls (ASCII '_' and 'X' for guaranteed Wine font support)
            HWND hBMin   = CreateWindowW(L"BUTTON", L"_", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 544, 10, 28, 24, hwnd, (HMENU)ID_BTN_MIN, NULL, NULL);
            HWND hBClose = CreateWindowW(L"BUTTON", L"X", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 576, 10, 28, 24, hwnd, (HMENU)ID_BTN_CLOSE, NULL, NULL);

            // Row 1: WildStar Directory
            HWND hL1 = CreateWindowW(L"STATIC", L"INSTALL DIRECTORY", WS_VISIBLE | WS_CHILD, 24, 87, 145, 18, hwnd, NULL, NULL, NULL);
            HWND hE1 = CreateWindowW(L"EDIT", L"", WS_VISIBLE | WS_CHILD | ES_AUTOHSCROLL, 176, 82, 320, 26, hwnd, (HMENU)ID_EDIT_DIR, NULL, NULL);
            HWND hB1 = CreateWindowW(L"BUTTON", L"BROWSE...", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 506, 81, 86, 28, hwnd, (HMENU)ID_BTN_BROWSE, NULL, NULL);

            // Row 2: Server Host, Locale & DC ID
            HWND hL2 = CreateWindowW(L"STATIC", L"NEXUS REALM HOST", WS_VISIBLE | WS_CHILD, 24, 127, 145, 18, hwnd, NULL, NULL, NULL);
            HWND hE2 = CreateWindowW(L"EDIT", L"", WS_VISIBLE | WS_CHILD | ES_AUTOHSCROLL, 176, 122, 214, 26, hwnd, (HMENU)ID_EDIT_HOST, NULL, NULL);

            HWND hL3 = CreateWindowW(L"STATIC", L"LOCALE", WS_VISIBLE | WS_CHILD, 404, 127, 52, 18, hwnd, NULL, NULL, NULL);
            HWND hE3 = CreateWindowW(L"EDIT", L"", WS_VISIBLE | WS_CHILD | ES_CENTER, 458, 122, 38, 26, hwnd, (HMENU)ID_EDIT_LANG, NULL, NULL);

            HWND hL4 = CreateWindowW(L"STATIC", L"DC ID", WS_VISIBLE | WS_CHILD, 508, 127, 40, 18, hwnd, NULL, NULL, NULL);
            HWND hE4 = CreateWindowW(L"EDIT", L"", WS_VISIBLE | WS_CHILD | ES_CENTER, 550, 122, 42, 26, hwnd, (HMENU)ID_EDIT_DCID, NULL, NULL);

            // Row 3: Manifest Status Panel
            HWND hL5 = CreateWindowW(L"STATIC", L"MANIFEST STATUS", WS_VISIBLE | WS_CHILD, 24, 178, 145, 18, hwnd, NULL, NULL, NULL);
            HWND hSt = CreateWindowW(L"STATIC", L"CHECKING...", WS_VISIBLE | WS_CHILD, 178, 178, 316, 22, hwnd, (HMENU)ID_LBL_STATUS, NULL, NULL);
            HWND hB2 = CreateWindowW(L"BUTTON", L"SYNC NOW", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 506, 172, 86, 28, hwnd, (HMENU)ID_BTN_FIXNOW, NULL, NULL);

            // Row 4: Auto-sync checkbox
            HWND hCk = CreateWindowW(L"BUTTON", L"Auto-repair Patch\\*.index manifest drift (> 2s) before launch",
                                     WS_VISIBLE | WS_CHILD | BS_AUTOCHECKBOX, 24, 212, 540, 20, hwnd, (HMENU)ID_CHK_AUTOSYNC, NULL, NULL);

            // Row 5: Action buttons
            HWND hB3 = CreateWindowW(L"BUTTON", L"SAVE CONFIG", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 304, 250, 122, 34, hwnd, (HMENU)ID_BTN_SAVE, NULL, NULL);
            HWND hB4 = CreateWindowW(L"BUTTON", L"LAUNCH WILDSTAR", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 438, 250, 154, 34, hwnd, (HMENU)ID_BTN_LAUNCH, NULL, NULL);

            SendMessageW(hL1, WM_SETFONT, (WPARAM)g_hFontLabel, TRUE);
            SendMessageW(hL2, WM_SETFONT, (WPARAM)g_hFontLabel, TRUE);
            SendMessageW(hL3, WM_SETFONT, (WPARAM)g_hFontLabel, TRUE);
            SendMessageW(hL4, WM_SETFONT, (WPARAM)g_hFontLabel, TRUE);
            SendMessageW(hL5, WM_SETFONT, (WPARAM)g_hFontLabel, TRUE);
            SendMessageW(hSt, WM_SETFONT, (WPARAM)g_hFontLabel, TRUE);
            SendMessageW(hCk, WM_SETFONT, (WPARAM)g_hFontSub, TRUE);

            SendMessageW(hE1, WM_SETFONT, (WPARAM)g_hFontInput, TRUE);
            SendMessageW(hE2, WM_SETFONT, (WPARAM)g_hFontInput, TRUE);
            SendMessageW(hE3, WM_SETFONT, (WPARAM)g_hFontInput, TRUE);
            SendMessageW(hE4, WM_SETFONT, (WPARAM)g_hFontInput, TRUE);

            HWND btns[] = { hB1, hB2, hB3, hB4, hBMin, hBClose };
            for (int i = 0; i < 6; i++) {
                WNDPROC prev = (WNDPROC)SetWindowLongPtrW(btns[i], GWLP_WNDPROC, (LONG_PTR)BtnSubclassProc);
                if (!g_origBtnProc) g_origBtnProc = prev;
            }

            HWND edits[] = { hE1, hE2, hE3, hE4 };
            for (int i = 0; i < 4; i++) {
                WNDPROC prev = (WNDPROC)SetWindowLongPtrW(edits[i], GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);
                if (!g_origEditProc) g_origEditProc = prev;
                SetWindowPos(edits[i], NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
            }

            LoadConfig(hwnd);
            return 0;
        }
        case WM_NCHITTEST: {
            // Treat the custom title banner as a draggable caption while leaving the
            // native close/minimize controls and the rest of the window unchanged.
            LRESULT hit = DefWindowProcW(hwnd, msg, wParam, lParam);
            if (hit == HTCLIENT) {
                POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
                ScreenToClient(hwnd, &pt);
                if (pt.y < 62 && pt.x < 540) {
                    return HTCAPTION;
                }
            }
            return hit;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);

            RECT client;
            GetClientRect(hwnd, &client);
            FillRect(hdc, &client, g_hBrMain);

            // Top Nexus Header Banner
            RECT hdr = { 1, 1, client.right - 1, 62 };
            HBRUSH hHdr = CreateSolidBrush(COL_BG_HEADER);
            FillRect(hdc, &hdr, hHdr);
            DeleteObject(hHdr);

            // Cyan & Gold sci-fi accent bar below header
            HPEN hCyanPen = CreatePen(PS_SOLID, 2, COL_CYAN);
            HPEN hOldPen = (HPEN)SelectObject(hdc, hCyanPen);
            MoveToEx(hdc, 1, 62, NULL);
            LineTo(hdc, client.right - 1, 62);
            DeleteObject(hCyanPen);

            HPEN hGoldPen = CreatePen(PS_SOLID, 2, COL_GOLD);
            SelectObject(hdc, hGoldPen);
            MoveToEx(hdc, 24, 62, NULL);
            LineTo(hdc, 130, 62);
            SelectObject(hdc, hOldPen);
            DeleteObject(hGoldPen);

            // Header Title & Subtitle
            SetBkMode(hdc, TRANSPARENT);
            HFONT hOldFont = (HFONT)SelectObject(hdc, g_hFontTitle);
            SetTextColor(hdc, COL_TEXT_MAIN);
            RECT rTitle = { 24, 10, 535, 36 };
            DrawTextW(hdc, L"WILDSTAR", -1, &rTitle, DT_LEFT | DT_SINGLELINE);

            SetTextColor(hdc, COL_CYAN);
            RECT rTag = { 138, 10, 535, 36 };
            DrawTextW(hdc, L"// NEXUS LAUNCHER", -1, &rTag, DT_LEFT | DT_SINGLELINE);

            SelectObject(hdc, g_hFontSub);
            SetTextColor(hdc, COL_TEXT_MUTED);
            RECT rSub = { 25, 37, 535, 55 };
            DrawTextW(hdc, L"PRIVATE SERVER BOOTSTRAPPER  &  MANIFEST INTEGRITY CONTROLLER", -1, &rSub, DT_LEFT | DT_SINGLELINE);
            SelectObject(hdc, hOldFont);

            // Recessed Panel Card around Manifest Status
            RECT card = { 16, 162, client.right - 16, 238 };
            FillRect(hdc, &card, g_hBrPanel);
            DrawFramedBox(hdc, card, COL_CYAN_DIM);

            // Crisp 1px outer cyan window border
            DrawFramedBox(hdc, client, COL_CYAN);

            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DRAWITEM: {
            DRAWITEMSTRUCT *dis = (DRAWITEMSTRUCT *)lParam;
            if (dis->CtlType == ODT_BUTTON) {
                DrawSciFiButton(dis);
                return TRUE;
            }
            break;
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, COL_TEXT_MAIN);
            SetBkColor(hdc, COL_BG_INPUT);
            return (LRESULT)g_hBrInput;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wParam;
            HWND hCtrl = (HWND)lParam;
            int id = GetDlgCtrlID(hCtrl);
            SetBkMode(hdc, TRANSPARENT);

            if (id == ID_LBL_STATUS) {
                SetTextColor(hdc, (g_syncState == 0) ? COL_STATUS_OK : COL_STATUS_ERR);
                return (LRESULT)g_hBrPanel;
            }
            if (id == ID_CHK_AUTOSYNC) {
                SetTextColor(hdc, COL_TEXT_MAIN);
                return (LRESULT)g_hBrPanel;
            }
            SetTextColor(hdc, COL_TEXT_MUTED);
            RECT rCtrl;
            GetWindowRect(hCtrl, &rCtrl);
            MapWindowPoints(HWND_DESKTOP, hwnd, (LPPOINT)&rCtrl, 2);
            return (LRESULT)((rCtrl.top >= 162 && rCtrl.bottom <= 238) ? g_hBrPanel : g_hBrMain);
        }
        case WM_COMMAND:
            // Refresh the manifest when the install-directory field loses focus.
            if (HIWORD(wParam) == EN_KILLFOCUS && LOWORD(wParam) == ID_EDIT_DIR) {
                RefreshSyncStatus(hwnd);
                return 0;
            }
            switch (LOWORD(wParam)) {
                case ID_BTN_MIN:
                    ShowWindow(hwnd, SW_MINIMIZE);
                    break;
                case ID_BTN_CLOSE:
                    DestroyWindow(hwnd);
                    break;
                case ID_BTN_BROWSE:
                    BrowseFolder(hwnd);
                    break;
                case ID_BTN_FIXNOW: {
                    wchar_t dir[MAX_PATH];
                    GetDlgItemTextW(hwnd, ID_EDIT_DIR, dir, MAX_PATH);
                    int total = 0;
                    int fixed = CheckOrSyncPatchTimestamps(dir, TRUE, &total);
                    RefreshSyncStatus(hwnd);
                    if (fixed > 0) {
                        wchar_t msg[256];
                        swprintf(msg, 256, L"Synced %d out-of-sync Patch\\*.index file(s) to their Patch.index manifest timestamps.", fixed);
                        MessageBoxW(hwnd, msg, L"Manifest Synced", MB_OK | MB_ICONINFORMATION);
                    } else if (fixed == 0) {
                        MessageBoxW(hwnd, L"All Patch\\*.index files already match their Patch.index manifest timestamps (within 2s).", L"Manifest Verified", MB_OK | MB_ICONINFORMATION);
                    } else {
                        MessageBoxW(hwnd, L"Could not read Patch\\Patch.index in the selected folder.", L"Manifest Error", MB_OK | MB_ICONWARNING);
                    }
                    break;
                }
                case ID_BTN_SAVE:
                    SaveConfig(hwnd);
                    RefreshSyncStatus(hwnd);
                    MessageBoxW(hwnd, L"Configuration saved to wildstar-launcher.ini.", L"Config Saved", MB_OK | MB_ICONINFORMATION);
                    break;
                case ID_BTN_LAUNCH:
                    LaunchGame(hwnd);
                    break;
            }
            return 0;
        case WM_DESTROY:
            DeleteObject(g_hBrMain);
            DeleteObject(g_hBrPanel);
            DeleteObject(g_hBrInput);
            DeleteObject(g_hFontTitle);
            DeleteObject(g_hFontSub);
            DeleteObject(g_hFontLabel);
            DeleteObject(g_hFontInput);
            DeleteObject(g_hFontBtn);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// Application entry point: initialize COM, derive the INI path beside the executable,
// register and center the popup window, then run the Win32 message loop.
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    GetModuleFileNameW(NULL, g_iniPath, MAX_PATH);
    wchar_t *dot = wcsrchr(g_iniPath, L'.');
    if (dot) wcscpy(dot, L".ini");

    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hbrBackground = NULL;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = L"WildStarNexusLauncher";
    RegisterClassW(&wc);

    int winW = 616, winH = 304;
    int posX = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
    int posY = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;

    HWND hwnd = CreateWindowExW(
        0, L"WildStarNexusLauncher", L"WildStar // Nexus Launcher",
        WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU,
        posX, posY, winW, winH,
        NULL, NULL, hInst, NULL
    );

    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return 0;
}