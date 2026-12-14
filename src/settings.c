// settings.c - launcher settings
//
// Defaults, INI load/save, normalization and validation of the launcher settings.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#include "settings.h"

#include "install_path.h"

#include <wchar.h>
#include <wctype.h>

/// The section all settings live in.
#define INI_SECTION L"WildStar"

/// Strips leading and trailing whitespace in place.
///
/// @param text  The string to trim; modified.
static void Trim(wchar_t* text) {
    size_t len = wcslen(text);
    while (len > 0 && iswspace(text[len - 1])) text[--len] = L'\0';
    size_t lead = 0;
    while (text[lead] && iswspace(text[lead])) lead++;
    if (lead) memmove(text, text + lead, (wcslen(text + lead) + 1) * sizeof(wchar_t));
}

/// Checks that a launch argument is one token: launch arguments are passed unquoted, so it must be non-empty
/// and contain no whitespace or quotes.
///
/// @param text  The value to check.
/// @return true if it is a single token.
static bool IsToken(const wchar_t* text) {
    if (!text[0]) return false;
    for (; *text; text++) {
        if (iswspace(*text) || *text == L'"') return false;
    }
    return true;
}

/// Checks that the string is non-empty and made only of ASCII digits.
///
/// @param text  The value to check.
/// @return true if it is all digits.
static bool IsDigits(const wchar_t* text) {
    if (!text[0]) return false;
    for (; *text; text++) {
        if (*text < L'0' || *text > L'9') return false;
    }
    return true;
}

/// Copies the built-in default values into `settings`.
void Settings_SetDefaults(Settings* settings) {
    wcscpy(settings->installDir, L"C:\\Program Files (x86)\\NCSOFT\\WildStar");
    wcscpy(settings->host, L"bezgelor.com");
    wcscpy(settings->lang, L"en");
    wcscpy(settings->realmDc, L"9");
    settings->autoSync = true;
}

/// Starts from the defaults and lets each key present in the INI file override its value.
void Settings_Load(Settings* settings, const wchar_t* iniPath) {
    Settings_SetDefaults(settings);
    wchar_t def[MAX_PATH];

    wcscpy(def, settings->installDir);
    GetPrivateProfileStringW(INI_SECTION, L"InstallDir", def, settings->installDir, MAX_PATH, iniPath);
    wcscpy(def, settings->host);
    GetPrivateProfileStringW(INI_SECTION, L"Host", def, settings->host, SETTINGS_HOST_MAX, iniPath);
    wcscpy(def, settings->lang);
    GetPrivateProfileStringW(INI_SECTION, L"Lang", def, settings->lang, SETTINGS_LANG_MAX, iniPath);
    wcscpy(def, settings->realmDc);
    GetPrivateProfileStringW(INI_SECTION, L"RealmDC", def, settings->realmDc, SETTINGS_DC_MAX, iniPath);
    settings->autoSync = GetPrivateProfileIntW(INI_SECTION, L"AutoSyncIndex", 1, iniPath) != 0;
}

/// Writes every key, and reports failure if any single write failed.
bool Settings_Save(const Settings* settings, const wchar_t* iniPath) {
    bool ok = true;
    ok = WritePrivateProfileStringW(INI_SECTION, L"InstallDir", settings->installDir, iniPath) && ok;
    ok = WritePrivateProfileStringW(INI_SECTION, L"Host", settings->host, iniPath) && ok;
    ok = WritePrivateProfileStringW(INI_SECTION, L"Lang", settings->lang, iniPath) && ok;
    ok = WritePrivateProfileStringW(INI_SECTION, L"RealmDC", settings->realmDc, iniPath) && ok;
    ok = WritePrivateProfileStringW(INI_SECTION, L"AutoSyncIndex", settings->autoSync ? L"1" : L"0", iniPath) && ok;
    return ok;
}

/// Trims each text field and normalizes the install directory.
void Settings_Normalize(Settings* settings) {
    Trim(settings->installDir);
    Trim(settings->host);
    Trim(settings->lang);
    Trim(settings->realmDc);

    wchar_t root[MAX_PATH];
    InstallPath_Normalize(settings->installDir, root, MAX_PATH);
    wcscpy(settings->installDir, root);
}

/// Checks the fields in the order they appear in the window and returns the first problem found.
const wchar_t* Settings_Validate(const Settings* settings) {
    if (!settings->installDir[0]) return L"Select your WildStar install directory.";
    if (!IsToken(settings->host)) return L"Server address must be a single value with no spaces.";
    if (!IsToken(settings->lang)) return L"Language must be a single value such as \"en\".";
    if (!IsDigits(settings->realmDc)) return L"DC ID must be a number.";
    return nullptr;
}

/// Takes the executable's own path and swaps its extension for `.ini`.
void Settings_IniPathForExe(wchar_t* iniPath, const size_t iniPathCapacity) {
    GetModuleFileNameW(nullptr, iniPath, (DWORD)iniPathCapacity);
    wchar_t* slash = wcsrchr(iniPath, L'\\');
    wchar_t* dot = wcsrchr(iniPath, L'.');
    if (dot && (!slash || dot > slash)) {
        *dot = L'\0';
    }
    wcsncat(iniPath, L".ini", iniPathCapacity - wcslen(iniPath) - 1);
}
