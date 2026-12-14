// launcher.c - starting WildStar
//
// Builds the path and the command line for WildStar64.exe and starts it.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#include "launcher.h"

#include "install_path.h"

#include <stdio.h>

/// Joins `installDir`, `Client64` and `WildStar64.exe`.
bool Launcher_GetExePath(const Settings* settings, wchar_t* exePath, const size_t exePathCapacity) {
    wchar_t clientDir[MAX_PATH];
    return InstallPath_Join(clientDir, MAX_PATH, settings->installDir, L"Client64") &&
        InstallPath_Join(exePath, exePathCapacity, clientDir, L"WildStar64.exe");
}

/// Builds the server command line and starts WildStar64.exe in its own folder; the thread handle is closed here.
bool Launcher_Start(const Settings* settings, HANDLE* process) {
    wchar_t workDir[MAX_PATH], exePath[MAX_PATH], cmdLine[2048];

    if (!InstallPath_Join(workDir, MAX_PATH, settings->installDir, L"Client64") ||
        !Launcher_GetExePath(settings, exePath, MAX_PATH)) {
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return false;
    }

    // Deliberately no program name in front: WildStar64.exe reads the first word of
    // its command line as /auth, like the retail launcher's settings own start. With a
    // program name first it starts the 32-bit launcher instead, which uses the
    // original service's settings addresses and crashes at connect.
    // See https://bezgelor.com/community/docs/linux-client
    const int n = _snwprintf(cmdLine, 2048,
                             L"/auth %ls /authNc %ls /lang %ls /patcher %ls"
                             L" /SettingsKey WildStar /realmDataCenterId %ls",
                             settings->host, settings->host, settings->lang, settings->host, settings->realmDc);
    if (n < 0 || n >= 2048) {
        SetLastError(ERROR_BUFFER_OVERFLOW);
        return false;
    }

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    ZeroMemory(&pi, sizeof pi);
    si.cb = sizeof si;
    if (!CreateProcessW(exePath, cmdLine, nullptr, nullptr,
                        FALSE, 0, nullptr, workDir, &si, &pi)) {
        return false;
    }

    CloseHandle(pi.hThread);
    *process = pi.hProcess;
    return true;
}
