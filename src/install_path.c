#include "install_path.h"

#include <wchar.h>

// Case-insensitive check that the first len characters of s end with suffix.
static BOOL HasSuffixNoCase(const wchar_t *s, size_t len, const wchar_t *suffix) {
    size_t sl = wcslen(suffix);
    return len >= sl && _wcsicmp(s + len - sl, suffix) == 0;
}

// Normalize a path to the WildStar install root (see install_path.h).
void InstallPath_Normalize(const wchar_t *raw, wchar_t *out, size_t outLen) {
    wcsncpy(out, raw, outLen - 1);
    out[outLen - 1] = L'\0';

    for (size_t i = 0; out[i]; i++) {
        if (out[i] == L'/') out[i] = L'\\';
    }

    size_t len = wcslen(out);
    while (len > 0 && out[len - 1] == L'\\') out[--len] = L'\0';

    if (HasSuffixNoCase(out, len, L"\\Client64")) {
        out[len - wcslen(L"\\Client64")] = L'\0';
    } else if (HasSuffixNoCase(out, len, L"\\Patch")) {
        out[len - wcslen(L"\\Patch")] = L'\0';
    }
}

// Join base and rel with a backslash, failing cleanly on truncation (see install_path.h).
BOOL InstallPath_Join(wchar_t *out, size_t outLen, const wchar_t *base, const wchar_t *rel) {
    int n = _snwprintf(out, outLen, L"%ls\\%ls", base, rel);
    if (n < 0 || (size_t)n >= outLen) {
        out[0] = L'\0';
        return FALSE;
    }
    return TRUE;
}
