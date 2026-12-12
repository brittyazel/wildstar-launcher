#include "patchindex_check.h"

#include "install_path.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// FILETIME ticks are 100ns; only drift above two seconds counts, to allow for
// normal filesystem timestamp granularity.
#define DRIFT_TOLERANCE_TICKS 20000000ULL

#define MANIFEST_MIN_SIZE   0x230
#define MANIFEST_MAX_SIZE   (64 * 1024 * 1024)
#define OFF_TABLE           0x218  // offset of the block table
#define OFF_COUNT           0x220  // number of block table entries
#define OFF_ASSET_INDEX     0x228  // block table slot of the asset index entry
#define BLOCK_ENTRY_SIZE    16
#define DIR_ENTRY_SIZE      8
#define FILE_ENTRY_SIZE     56

// Little-endian readers that are safe on unaligned data.
static uint32_t Rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, sizeof v); return v; }
static uint64_t Rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, sizeof v); return v; }

// Located file table inside the loaded manifest.
typedef struct {
    const uint8_t *data;
    size_t size;
    uint32_t fileCount;
    uint64_t entries;  // offset of the first file record
    uint64_t names;    // offset of the filename string table
} FileTable;

// Combine a FILETIME into a single 64-bit tick count.
static ULONGLONG FileTimeToU64(const FILETIME *ft) {
    ULARGE_INTEGER u;
    u.LowPart = ft->dwLowDateTime;
    u.HighPart = ft->dwHighDateTime;
    return u.QuadPart;
}

// Split a 64-bit tick count into a FILETIME.
static FILETIME U64ToFileTime(ULONGLONG ticks) {
    FILETIME ft;
    ft.dwLowDateTime = (DWORD)(ticks & 0xFFFFFFFFULL);
    ft.dwHighDateTime = (DWORD)(ticks >> 32);
    return ft;
}

// Read the whole manifest into a malloc'd buffer. Returns NULL on any failure.
static uint8_t *LoadManifest(const wchar_t *path, size_t *outSize) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;

    LARGE_INTEGER sz;
    uint8_t *buf = NULL;
    if (GetFileSizeEx(h, &sz) && sz.QuadPart >= MANIFEST_MIN_SIZE && sz.QuadPart <= MANIFEST_MAX_SIZE) {
        buf = (uint8_t *)malloc((size_t)sz.QuadPart);
        DWORD got = 0;
        if (buf && (!ReadFile(h, buf, (DWORD)sz.QuadPart, &got, NULL) || got != (DWORD)sz.QuadPart)) {
            free(buf);
            buf = NULL;
        }
        if (buf) *outSize = (size_t)sz.QuadPart;
    }
    CloseHandle(h);
    return buf;
}

// Walk the block table to the Patch\*.index file table. All offsets come from
// the file and are bounds-checked without arithmetic that could overflow.
static BOOL LocateFileTable(const uint8_t *d, size_t size, FileTable *ft) {
    uint64_t table = Rd64(d + OFF_TABLE);
    uint64_t count = Rd64(d + OFF_COUNT);
    uint64_t aidx  = Rd64(d + OFF_ASSET_INDEX);

    if (count > size / BLOCK_ENTRY_SIZE || table > size - count * BLOCK_ENTRY_SIZE) return FALSE;
    if (aidx >= count) return FALSE;

    // The asset-index entry names the block holding the root directory/file table.
    uint64_t a = Rd64(d + table + BLOCK_ENTRY_SIZE * aidx);
    if (a > size || size - a < 16) return FALSE;

    uint32_t rootBlock = Rd32(d + a + 12);
    if (rootBlock >= count) return FALSE;

    // Root block: dir count, file count, dir entries, file records, name table.
    uint64_t root = Rd64(d + table + BLOCK_ENTRY_SIZE * (uint64_t)rootBlock);
    if (root > size || size - root < 8) return FALSE;

    uint32_t ndirs  = Rd32(d + root);
    uint32_t nfiles = Rd32(d + root + 4);
    uint64_t ent    = root + 8 + (uint64_t)DIR_ENTRY_SIZE * ndirs;
    uint64_t names  = ent + (uint64_t)FILE_ENTRY_SIZE * nfiles;
    if (names > size) return FALSE;

    ft->data = d;
    ft->size = size;
    ft->fileCount = nfiles;
    ft->entries = ent;
    ft->names = names;
    return TRUE;
}

// Reject names that could escape the Patch directory.
static BOOL IsSafeRelativeName(const wchar_t *name) {
    if (!name[0] || name[0] == L'\\' || name[0] == L'/') return FALSE;
    if (wcschr(name, L':') || wcsstr(name, L"..")) return FALSE;
    return TRUE;
}

// Resolve record i to a full path plus its expected timestamp and size.
// Returns FALSE for records that cannot be safely resolved.
static BOOL ResolveRecord(const FileTable *t, uint32_t i, const wchar_t *patchDir,
                          wchar_t *target, size_t targetLen,
                          ULONGLONG *wantTime, ULONGLONG *wantSize) {
    const uint8_t *rec = t->data + t->entries + (uint64_t)FILE_ENTRY_SIZE * i;
    uint32_t nameOff = Rd32(rec);
    *wantTime = Rd64(rec + 8);
    *wantSize = Rd64(rec + 16);

    uint64_t nameStart = t->names + nameOff;
    if (nameStart >= t->size) return FALSE;

    const char *ansi = (const char *)(t->data + nameStart);
    size_t maxLen = t->size - (size_t)nameStart;
    if (strnlen(ansi, maxLen) == maxLen) return FALSE;  // unterminated

    wchar_t wName[MAX_PATH];
    if (!MultiByteToWideChar(CP_ACP, 0, ansi, -1, wName, MAX_PATH)) return FALSE;
    if (!IsSafeRelativeName(wName)) return FALSE;

    return InstallPath_Join(target, targetLen, patchDir, wName);
}

// Set a file's last-write time; returns FALSE if it cannot be opened or written.
static BOOL SetLastWriteTime(const wchar_t *path, ULONGLONG ticks) {
    HANDLE h = CreateFileW(path, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    FILETIME ft = U64ToFileTime(ticks);
    BOOL ok = SetFileTime(h, NULL, NULL, &ft);
    CloseHandle(h);
    return ok;
}

// Check (and optionally repair) Patch\*.index timestamps against the manifest (see patchindex_check.h).
PatchIndexResult PatchIndex_Check(const wchar_t *installDir, BOOL applyFix) {
    PatchIndexResult r = { PATCH_INDEX_MISSING, 0, 0, 0 };

    wchar_t root[MAX_PATH], patchDir[MAX_PATH], manifestPath[MAX_PATH];
    InstallPath_Normalize(installDir, root, MAX_PATH);
    if (!InstallPath_Join(patchDir, MAX_PATH, root, L"Patch") ||
        !InstallPath_Join(manifestPath, MAX_PATH, patchDir, L"Patch.index")) {
        return r;
    }

    size_t size = 0;
    uint8_t *data = LoadManifest(manifestPath, &size);
    if (!data) return r;

    FileTable table;
    if (!LocateFileTable(data, size, &table)) {
        free(data);
        r.status = PATCH_INDEX_INVALID;
        return r;
    }

    r.status = PATCH_INDEX_OK;
    for (uint32_t i = 0; i < table.fileCount; i++) {
        wchar_t target[MAX_PATH];
        ULONGLONG wantTime, wantSize;
        if (!ResolveRecord(&table, i, patchDir, target, MAX_PATH, &wantTime, &wantSize)) continue;

        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (!GetFileAttributesExW(target, GetFileExInfoStandard, &fad)) continue;
        if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;

        // A size mismatch means a timestamp-only comparison would be misleading.
        ULONGLONG actualSize = ((ULONGLONG)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
        if (actualSize != wantSize) continue;

        r.checked++;
        ULONGLONG actual = FileTimeToU64(&fad.ftLastWriteTime);
        ULONGLONG diff = wantTime >= actual ? wantTime - actual : actual - wantTime;
        if (diff <= DRIFT_TOLERANCE_TICKS) continue;

        r.drifted++;
        if (applyFix && SetLastWriteTime(target, wantTime)) r.fixed++;
    }

    free(data);
    return r;
}
