// theme.c - colors, brushes and fonts
//
// Loads the embedded Inter fonts for this process and creates the shared brushes and fonts.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#include "theme.h"

#include "resource_ids.h"

/// The shared GDI objects (declared in theme.h).
Theme g_theme;

/// The embedded font resources to register.
static constexpr int FONT_RESOURCES[] = {IDR_FONT_REGULAR, IDR_FONT_SEMIBOLD, IDR_FONT_BOLD};
#define FONT_COUNT (sizeof FONT_RESOURCES / sizeof FONT_RESOURCES[0])

/// Handles from registering the embedded fonts, kept so they can be removed again.
static HANDLE s_fontHandles[FONT_COUNT];

// Face names: Inter's SemiBold ships as its own family ("Inter SemiBold" at regular weight);
// Regular and Bold are weights of the "Inter" family.
#define FACE_INTER          L"Inter"
#define FACE_INTER_SEMIBOLD L"Inter SemiBold"

/// Registers an embedded font resource for this process only. A failure is non-fatal: GDI substitutes a
/// system font of the same name.
///
/// @param resourceId  The RCDATA resource ID of the font file.
/// @return The registration handle, or `nullptr` if it failed.
static HANDLE LoadEmbeddedFont(const int resourceId) {
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (!res) return nullptr;
    const HGLOBAL mem = LoadResource(nullptr, res);
    const void* data = mem ? LockResource(mem) : nullptr;
    if (!data) return nullptr;

    DWORD installed = 0;
    return AddFontMemResourceEx((PVOID)data, SizeofResource(nullptr, res), nullptr, &installed);
}

/// Creates a ClearType font.
///
/// @param height  Height in pixels.
/// @param weight  `FW_*` weight.
/// @param family  `FF_*` family, used if the face is missing.
/// @param face    Face name.
/// @return The font.
static HFONT MakeFont(const int height, const int weight, const int family, const wchar_t* face) {
    return CreateFontW(height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       family, face);
}

/// Registers the embedded fonts first, so the font creation below finds them by name.
void Theme_Create() {
    for (size_t i = 0; i < FONT_COUNT; i++) s_fontHandles[i] = LoadEmbeddedFont(FONT_RESOURCES[i]);

    g_theme.brMain = CreateSolidBrush(COL_BG_MAIN);
    g_theme.brPanel = CreateSolidBrush(COL_BG_PANEL);
    g_theme.brInput = CreateSolidBrush(COL_BG_INPUT);

    g_theme.fontTitle = MakeFont(22, FW_BOLD, FF_SWISS, FACE_INTER);
    g_theme.fontSub = MakeFont(12, FW_NORMAL, FF_SWISS, FACE_INTER_SEMIBOLD);
    g_theme.fontLabel = MakeFont(13, FW_BOLD, FF_SWISS, FACE_INTER);
    g_theme.fontInput = MakeFont(14, FW_NORMAL, FF_SWISS, FACE_INTER);
    g_theme.fontButton = MakeFont(13, FW_BOLD, FF_SWISS, FACE_INTER);
}

/// Deletes the brushes and fonts, unregisters the embedded fonts and clears `g_theme`.
void Theme_Destroy() {
    const HGDIOBJ objs[] = {
            g_theme.brMain, g_theme.brPanel, g_theme.brInput,
            g_theme.fontTitle, g_theme.fontSub, g_theme.fontLabel,
            g_theme.fontInput, g_theme.fontButton
        };
    for (size_t i = 0; i < sizeof objs / sizeof objs[0]; i++) DeleteObject(objs[i]);
    for (size_t i = 0; i < FONT_COUNT; i++) {
        if (s_fontHandles[i]) RemoveFontMemResourceEx(s_fontHandles[i]);
        s_fontHandles[i] = nullptr;
    }
    ZeroMemory(&g_theme, sizeof g_theme);
}
