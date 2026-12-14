// settings.h - launcher settings
//
// The values the user edits (install folder, server, language, realm), their defaults,
// saving to and loading from the INI file, and validation before a launch.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#ifndef WSL_SETTINGS_H
#define WSL_SETTINGS_H

#include "common.h"

#define SETTINGS_HOST_MAX 128 ///< Size of `Settings.host`, in characters.
#define SETTINGS_LANG_MAX 16 ///< Size of `Settings.lang`, in characters.
#define SETTINGS_DC_MAX   16 ///< Size of `Settings.realmDc`, in characters.

/// Everything the user can change in the launcher.
typedef struct {
    wchar_t installDir[MAX_PATH]; ///< The WildStar install root.
    wchar_t host[SETTINGS_HOST_MAX]; ///< Server address.
    wchar_t lang[SETTINGS_LANG_MAX]; ///< Language code, e.g. `en`.
    wchar_t realmDc[SETTINGS_DC_MAX]; ///< Realm data center ID, digits only.
    bool autoSync; ///< Repair drifted patch timestamps before each launch.
} Settings;

/// Call to start from the built-in defaults.
///
/// @param settings  Receives the defaults.
void Settings_SetDefaults(Settings* settings);

/// Call to read the settings file. A missing file or key keeps its default, so this never fails.
///
/// @param settings        Receives the settings.
/// @param iniPath  Path of the INI file.
void Settings_Load(Settings* settings, const wchar_t* iniPath);

/// Call to write the settings file. Normalize and validate first.
///
/// @param settings        The settings to save.
/// @param iniPath  Path of the INI file.
/// @return false if any write failed.
bool Settings_Save(const Settings* settings, const wchar_t* iniPath);

/// Call on settings read from the user, before validating or saving: trims whitespace and reduces `installDir`
/// to the install root.
///
/// @param settings  The settings; modified.
void Settings_Normalize(Settings* settings);

/// Call before launching to check that the settings are usable.
///
/// @param settings  The normalized settings.
/// @return `nullptr` if the settings can launch, otherwise a static, user-facing reason.
[[nodiscard]] const wchar_t* Settings_Validate(const Settings* settings);

/// Call to find the settings file for the running program: the executable's own path with `.ini` in place of
/// its extension.
///
/// @param iniPath     Receives the path.
/// @param iniPathCapacity  Size of `iniPath`, in characters.
void Settings_IniPathForExe(wchar_t* iniPath, size_t iniPathCapacity);

#endif
