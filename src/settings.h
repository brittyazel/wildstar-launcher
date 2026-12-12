#ifndef WSL_SETTINGS_H
#define WSL_SETTINGS_H

#include "common.h"

#define SETTINGS_HOST_MAX 128
#define SETTINGS_LANG_MAX 16
#define SETTINGS_DC_MAX   16

typedef struct {
    wchar_t installDir[MAX_PATH];
    wchar_t host[SETTINGS_HOST_MAX];
    wchar_t lang[SETTINGS_LANG_MAX];
    wchar_t realmDc[SETTINGS_DC_MAX];
    BOOL autoSync;
} Settings;

// Fill in the built-in defaults.
void Settings_SetDefaults(Settings *s);

// Load from the INI file; missing keys keep their defaults.
void Settings_Load(Settings *s, const wchar_t *iniPath);

// Persist to the INI file. Returns FALSE if any write failed.
BOOL Settings_Save(const Settings *s, const wchar_t *iniPath);

// Trim whitespace and reduce installDir to the install root.
void Settings_Normalize(Settings *s);

// Returns NULL if the settings are usable for launching, else a user-facing reason.
const wchar_t *Settings_Validate(const Settings *s);

// Derive "<exe path without extension>.ini" for the running executable.
void Settings_IniPathForExe(wchar_t *out, size_t outLen);

#endif
