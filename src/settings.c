#include "settings.h"

#include "install_path.h"

#include <wchar.h>
#include <wctype.h>

#define INI_SECTION L"WildStar"

// Strip leading and trailing whitespace in place.
static void Trim(wchar_t *s) {
    size_t len = wcslen(s);
    while (len > 0 && iswspace(s[len - 1])) s[--len] = L'\0';
    size_t lead = 0;
    while (s[lead] && iswspace(s[lead])) lead++;
    if (lead) memmove(s, s + lead, (wcslen(s + lead) + 1) * sizeof(wchar_t));
}

// Launch arguments are passed unquoted, so they must be single tokens.
static BOOL IsToken(const wchar_t *s) {
    if (!s[0]) return FALSE;
    for (; *s; s++) {
        if (iswspace(*s) || *s == L'"') return FALSE;
    }
    return TRUE;
}

// True for a non-empty string made only of ASCII digits.
static BOOL IsDigits(const wchar_t *s) {
    if (!s[0]) return FALSE;
    for (; *s; s++) {
        if (*s < L'0' || *s > L'9') return FALSE;
    }
    return TRUE;
}

// Fill in the built-in defaults.
void Settings_SetDefaults(Settings *s) {
    wcscpy(s->installDir, L"C:\\Program Files (x86)\\NCSOFT\\WildStar");
    wcscpy(s->host, L"bezgelor.com");
    wcscpy(s->lang, L"en");
    wcscpy(s->realmDc, L"9");
    s->autoSync = TRUE;
}

// Load from the INI file, falling back to defaults for missing keys.
void Settings_Load(Settings *s, const wchar_t *iniPath) {
    Settings_SetDefaults(s);
    wchar_t def[MAX_PATH];

    wcscpy(def, s->installDir);
    GetPrivateProfileStringW(INI_SECTION, L"InstallDir", def, s->installDir, MAX_PATH, iniPath);
    wcscpy(def, s->host);
    GetPrivateProfileStringW(INI_SECTION, L"Host", def, s->host, SETTINGS_HOST_MAX, iniPath);
    wcscpy(def, s->lang);
    GetPrivateProfileStringW(INI_SECTION, L"Lang", def, s->lang, SETTINGS_LANG_MAX, iniPath);
    wcscpy(def, s->realmDc);
    GetPrivateProfileStringW(INI_SECTION, L"RealmDC", def, s->realmDc, SETTINGS_DC_MAX, iniPath);
    s->autoSync = GetPrivateProfileIntW(INI_SECTION, L"AutoSyncIndex", 1, iniPath) != 0;
}

// Write all settings to the INI file; FALSE if any write failed.
BOOL Settings_Save(const Settings *s, const wchar_t *iniPath) {
    BOOL ok = TRUE;
    ok &= WritePrivateProfileStringW(INI_SECTION, L"InstallDir", s->installDir, iniPath);
    ok &= WritePrivateProfileStringW(INI_SECTION, L"Host", s->host, iniPath);
    ok &= WritePrivateProfileStringW(INI_SECTION, L"Lang", s->lang, iniPath);
    ok &= WritePrivateProfileStringW(INI_SECTION, L"RealmDC", s->realmDc, iniPath);
    ok &= WritePrivateProfileStringW(INI_SECTION, L"AutoSyncIndex", s->autoSync ? L"1" : L"0", iniPath);
    return ok;
}

// Trim fields and reduce the install directory to its root.
void Settings_Normalize(Settings *s) {
    Trim(s->installDir);
    Trim(s->host);
    Trim(s->lang);
    Trim(s->realmDc);

    wchar_t root[MAX_PATH];
    InstallPath_Normalize(s->installDir, root, MAX_PATH);
    wcscpy(s->installDir, root);
}

// Return a user-facing problem description, or NULL if the settings can launch.
const wchar_t *Settings_Validate(const Settings *s) {
    if (!s->installDir[0]) return L"Select your WildStar install directory.";
    if (!IsToken(s->host)) return L"Server address must be a single value with no spaces.";
    if (!IsToken(s->lang)) return L"Language must be a single value such as \"en\".";
    if (!IsDigits(s->realmDc)) return L"DC ID must be a number.";
    return NULL;
}

// Derive the INI path by swapping the exe's extension for .ini.
void Settings_IniPathForExe(wchar_t *out, size_t outLen) {
    GetModuleFileNameW(NULL, out, (DWORD)outLen);
    wchar_t *slash = wcsrchr(out, L'\\');
    wchar_t *dot = wcsrchr(out, L'.');
    if (dot && (!slash || dot > slash)) {
        *dot = L'\0';
    }
    wcsncat(out, L".ini", outLen - wcslen(out) - 1);
}
