#include "launcher.h"

#include "install_path.h"

#include <stdio.h>

// Build <installDir>\Client64\WildStar64.exe.
BOOL Launcher_GetExePath(const Settings *s, wchar_t *out, size_t outLen) {
    wchar_t clientDir[MAX_PATH];
    return InstallPath_Join(clientDir, MAX_PATH, s->installDir, L"Client64") &&
           InstallPath_Join(out, outLen, clientDir, L"WildStar64.exe");
}

// Start WildStar64.exe in Client64 with the server arguments; returns the process handle.
BOOL Launcher_Start(const Settings *s, HANDLE *process) {
    wchar_t workDir[MAX_PATH], exePath[MAX_PATH], cmdLine[2048];

    if (!InstallPath_Join(workDir, MAX_PATH, s->installDir, L"Client64") ||
        !Launcher_GetExePath(s, exePath, MAX_PATH)) {
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return FALSE;
    }

    // Deliberately no program name in front: WildStar64.exe reads the first word of
    // its command line as /auth, like the retail launcher's own start. With a
    // program name first it starts the 32-bit launcher instead, which uses the
    // original service's addresses and crashes at connect.
    // See https://bezgelor.com/community/docs/linux-client
    int n = _snwprintf(cmdLine, 2048,
                       L"/auth %ls /authNc %ls /lang %ls /patcher %ls"
                       L" /SettingsKey WildStar /realmDataCenterId %ls",
                       s->host, s->host, s->lang, s->host, s->realmDc);
    if (n < 0 || n >= 2048) {
        SetLastError(ERROR_BUFFER_OVERFLOW);
        return FALSE;
    }

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    ZeroMemory(&pi, sizeof pi);
    si.cb = sizeof si;
    if (!CreateProcessW(exePath, cmdLine, NULL, NULL, FALSE, 0, NULL, workDir, &si, &pi)) {
        return FALSE;
    }

    CloseHandle(pi.hThread);
    *process = pi.hProcess;
    return TRUE;
}
