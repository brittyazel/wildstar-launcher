#include "theme.h"

Theme g_theme;

// Create a ClearType font of the given pixel height, weight, and face.
static HFONT MakeFont(int height, int weight, int family, const wchar_t *face) {
    return CreateFontW(height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       family, face);
}

// Create the shared brushes and fonts.
void Theme_Create(void) {
    g_theme.brMain  = CreateSolidBrush(COL_BG_MAIN);
    g_theme.brPanel = CreateSolidBrush(COL_BG_PANEL);
    g_theme.brInput = CreateSolidBrush(COL_BG_INPUT);

    g_theme.fontTitle  = MakeFont(22, FW_BOLD,     FF_SWISS,  L"Segoe UI");
    g_theme.fontSub    = MakeFont(12, FW_SEMIBOLD, FF_SWISS,  L"Segoe UI");
    g_theme.fontLabel  = MakeFont(13, FW_BOLD,     FF_SWISS,  L"Segoe UI");
    g_theme.fontInput  = MakeFont(14, FW_NORMAL,   FF_MODERN, L"Consolas");
    g_theme.fontButton = MakeFont(13, FW_BOLD,     FF_SWISS,  L"Segoe UI");
}

// Delete the shared brushes and fonts.
void Theme_Destroy(void) {
    HGDIOBJ objs[] = { g_theme.brMain, g_theme.brPanel, g_theme.brInput,
                       g_theme.fontTitle, g_theme.fontSub, g_theme.fontLabel,
                       g_theme.fontInput, g_theme.fontButton };
    for (size_t i = 0; i < sizeof objs / sizeof objs[0]; i++) DeleteObject(objs[i]);
    ZeroMemory(&g_theme, sizeof g_theme);
}
