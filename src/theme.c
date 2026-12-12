#include "theme.h"

#include "resource_ids.h"

Theme g_theme;

static const int FONT_RESOURCES[] = { IDR_FONT_REGULAR, IDR_FONT_SEMIBOLD, IDR_FONT_BOLD };
#define FONT_COUNT (sizeof FONT_RESOURCES / sizeof FONT_RESOURCES[0])

static HANDLE s_fontHandles[FONT_COUNT];

// Inter's SemiBold ships as its own family ("Inter SemiBold" at regular weight);
// Regular and Bold are weights of the "Inter" family.
#define FACE_INTER          L"Inter"
#define FACE_INTER_SEMIBOLD L"Inter SemiBold"

// Register an embedded font resource for this process only. A failure is
// non-fatal: GDI substitutes a system font of the same name.
static HANDLE LoadEmbeddedFont(int resourceId) {
    HRSRC res = FindResourceW(NULL, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (!res) return NULL;
    HGLOBAL mem = LoadResource(NULL, res);
    const void *data = mem ? LockResource(mem) : NULL;
    if (!data) return NULL;

    DWORD installed = 0;
    return AddFontMemResourceEx((PVOID)data, SizeofResource(NULL, res), NULL, &installed);
}

// Create a ClearType font of the given pixel height, weight, and face.
static HFONT MakeFont(int height, int weight, int family, const wchar_t *face) {
    return CreateFontW(height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       family, face);
}

// Create the shared brushes and fonts.
void Theme_Create(void) {
    for (size_t i = 0; i < FONT_COUNT; i++) s_fontHandles[i] = LoadEmbeddedFont(FONT_RESOURCES[i]);

    g_theme.brMain  = CreateSolidBrush(COL_BG_MAIN);
    g_theme.brPanel = CreateSolidBrush(COL_BG_PANEL);
    g_theme.brInput = CreateSolidBrush(COL_BG_INPUT);

    g_theme.fontTitle  = MakeFont(22, FW_BOLD,   FF_SWISS, FACE_INTER);
    g_theme.fontSub    = MakeFont(12, FW_NORMAL, FF_SWISS, FACE_INTER_SEMIBOLD);
    g_theme.fontLabel  = MakeFont(13, FW_BOLD,   FF_SWISS, FACE_INTER);
    g_theme.fontInput  = MakeFont(14, FW_NORMAL, FF_SWISS, FACE_INTER);
    g_theme.fontButton = MakeFont(13, FW_BOLD,   FF_SWISS, FACE_INTER);
}

// Delete the shared brushes and fonts.
void Theme_Destroy(void) {
    HGDIOBJ objs[] = { g_theme.brMain, g_theme.brPanel, g_theme.brInput,
                       g_theme.fontTitle, g_theme.fontSub, g_theme.fontLabel,
                       g_theme.fontInput, g_theme.fontButton };
    for (size_t i = 0; i < sizeof objs / sizeof objs[0]; i++) DeleteObject(objs[i]);
    for (size_t i = 0; i < FONT_COUNT; i++) {
        if (s_fontHandles[i]) RemoveFontMemResourceEx(s_fontHandles[i]);
        s_fontHandles[i] = NULL;
    }
    ZeroMemory(&g_theme, sizeof g_theme);
}
