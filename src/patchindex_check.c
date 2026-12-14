// patchindex_check.c - Patch.index timestamp check
//
// Parses the WildStar Patch.index manifest and compares the timestamps of the Patch\*.index
// files with it. Offsets all come from the file, so every one is bounds-checked.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#include "patchindex_check.h"

#include "install_path.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/// FILETIME ticks are 100ns; only drift above two seconds counts, to allow for normal filesystem
/// timestamp granularity.
static constexpr unsigned long long DRIFT_TOLERANCE_TICKS = 20000000ULL;

// Layout of Patch.index.
static constexpr int MANIFEST_MIN_SIZE = 0x230; ///< Smaller than this cannot hold the header.
static constexpr int MANIFEST_MAX_SIZE = (64 * 1024 * 1024); ///< Larger than this is not read.
static constexpr int OFF_TABLE = 0x218; ///< Offset of the block table.
static constexpr int OFF_COUNT = 0x220; ///< Number of block table entries.
static constexpr int OFF_ASSET_INDEX = 0x228; ///< Block table slot of the asset index entry.
static constexpr int BLOCK_ENTRY_SIZE = 16; ///< Size of one block table entry.
static constexpr int DIR_ENTRY_SIZE = 8; ///< Size of one directory entry.
static constexpr int FILE_ENTRY_SIZE = 56; ///< Size of one file record.

/// Reads a little-endian 32-bit value; safe on unaligned data.
///
/// @param bytes  Where to read.
/// @return The value.
static uint32_t Rd32(const uint8_t* bytes) {
    uint32_t v;
    memcpy(&v, bytes, sizeof v);
    return v;
}

/// Reads a little-endian 64-bit value; safe on unaligned data.
///
/// @param bytes  Where to read.
/// @return The value.
static uint64_t Rd64(const uint8_t* bytes) {
    uint64_t v;
    memcpy(&v, bytes, sizeof v);
    return v;
}

/// The file table, located inside the loaded manifest.
typedef struct {
    const uint8_t* data; ///< The whole manifest.
    size_t size; ///< Its size, in bytes.
    uint32_t fileCount; ///< Number of file records.
    uint64_t entries; ///< Offset of the first file record.
    uint64_t names; ///< Offset of the filename string table.
} FileTable;

/// Combines a FILETIME into a single 64-bit tick count.
///
/// @param fileTime  The time.
/// @return Ticks of 100ns.
static ULONGLONG FileTimeToU64(const FILETIME* fileTime) {
    ULARGE_INTEGER u;
    u.LowPart = fileTime->dwLowDateTime;
    u.HighPart = fileTime->dwHighDateTime;
    return u.QuadPart;
}

/// Splits a 64-bit tick count into a FILETIME.
///
/// @param ticks  Ticks of 100ns.
/// @return The time.
static FILETIME U64ToFileTime(const ULONGLONG ticks) {
    FILETIME ft;
    ft.dwLowDateTime = (DWORD)(ticks & 0xFFFFFFFFULL);
    ft.dwHighDateTime = (DWORD)(ticks >> 32);
    return ft;
}

/// Reads the whole manifest into a malloc'd buffer, refusing sizes outside the expected range.
///
/// @param path     The manifest file.
/// @param outSize  Receives the size in bytes on success.
/// @return The buffer (free it), or `nullptr` on any failure.
static uint8_t* LoadManifest(const wchar_t* path, size_t* outSize) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return nullptr;

    LARGE_INTEGER sz;
    uint8_t* buf = nullptr;
    if (GetFileSizeEx(h, &sz) && sz.QuadPart >= MANIFEST_MIN_SIZE && sz.QuadPart <= MANIFEST_MAX_SIZE) {
        buf = (uint8_t*)malloc((size_t)sz.QuadPart);
        DWORD got = 0;
        if (buf && (!ReadFile(h, buf, (DWORD)sz.QuadPart, &got, nullptr) || got != (DWORD)sz.QuadPart)) {
            free(buf);
            buf = nullptr;
        }
        if (buf) *outSize = (size_t)sz.QuadPart;
    }
    CloseHandle(h);
    return buf;
}

/// Walks the block table to the Patch\*.index file table. All offsets come from the file and are
/// bounds-checked without arithmetic that could overflow.
///
/// @param manifest     The manifest.
/// @param size  Its size, in bytes.
/// @param fileTable    Receives the located table.
/// @return false if the layout is not understood.
static bool LocateFileTable(const uint8_t* manifest, const size_t size, FileTable* fileTable) {
    const uint64_t table = Rd64(manifest + OFF_TABLE);
    const uint64_t count = Rd64(manifest + OFF_COUNT);
    const uint64_t assetIndexSlot = Rd64(manifest + OFF_ASSET_INDEX);

    if (count > size / BLOCK_ENTRY_SIZE || table > size - count * BLOCK_ENTRY_SIZE) return false;
    if (assetIndexSlot >= count) return false;

    // The asset-index entry names the block holding the root directory/file table.
    const uint64_t assetEntry = Rd64(manifest + table + BLOCK_ENTRY_SIZE * assetIndexSlot);
    if (assetEntry > size || size - assetEntry < 16) return false;

    const uint32_t rootBlock = Rd32(manifest + assetEntry + 12);
    if (rootBlock >= count) return false;

    // Root block: dir count, file count, dir entries, file records, name table.
    const uint64_t root = Rd64(manifest + table + BLOCK_ENTRY_SIZE * (uint64_t)rootBlock);
    if (root > size || size - root < 8) return false;

    const uint32_t dirCount = Rd32(manifest + root);
    const uint32_t fileCount = Rd32(manifest + root + 4);
    const uint64_t entriesOffset = root + 8 + (uint64_t)DIR_ENTRY_SIZE * dirCount;
    const uint64_t namesOffset = entriesOffset + (uint64_t)FILE_ENTRY_SIZE * fileCount;
    if (namesOffset > size) return false;

    fileTable->data = manifest;
    fileTable->size = size;
    fileTable->fileCount = fileCount;
    fileTable->entries = entriesOffset;
    fileTable->names = namesOffset;
    return true;
}

/// Rejects names that could escape the Patch directory.
///
/// @param name  A file name from the manifest.
/// @return true if it is a plain relative name.
static bool IsSafeRelativeName(const wchar_t* name) {
    if (!name[0] || name[0] == L'\\' || name[0] == L'/') return false;
    if (wcschr(name, L':') || wcsstr(name, L"..")) return false;
    return true;
}

/// Resolves record `recordIndex` to a full path plus its expected timestamp and size.
///
/// @param table          The file table.
/// @param recordIndex          Record index.
/// @param patchDir   The Patch folder the names are relative to.
/// @param target     Receives the full path.
/// @param targetLen  Size of `target`, in characters.
/// @param wantTime   Receives the manifest's timestamp, in FILETIME ticks.
/// @param wantSize   Receives the manifest's file size.
/// @return false for records that cannot be safely resolved.
static bool ResolveRecord(const FileTable* table, const uint32_t recordIndex, const wchar_t* patchDir,
                          wchar_t* target, const size_t targetLen,
                          ULONGLONG* wantTime, ULONGLONG* wantSize) {
    const uint8_t* rec = table->data + table->entries + (uint64_t)FILE_ENTRY_SIZE * recordIndex;
    const uint32_t nameOff = Rd32(rec);
    *wantTime = Rd64(rec + 8);
    *wantSize = Rd64(rec + 16);

    const uint64_t nameStart = table->names + nameOff;
    if (nameStart >= table->size) return false;

    const char* ansi = (const char*)(table->data + nameStart);
    const size_t maxLen = table->size - (size_t)nameStart;
    if (strnlen(ansi, maxLen) == maxLen) return false; // unterminated

    wchar_t wName[MAX_PATH];
    if (!MultiByteToWideChar(CP_ACP, 0, ansi, -1, wName, MAX_PATH)) return false;
    if (!IsSafeRelativeName(wName)) return false;

    return InstallPath_Join(target, targetLen, patchDir, wName);
}

/// Sets a file's last-write time.
///
/// @param path   The file.
/// @param ticks  The new time, in FILETIME ticks.
/// @return false if the file cannot be opened or written.
static bool SetLastWriteTime(const wchar_t* path, const ULONGLONG ticks) {
    HANDLE h = CreateFileW(path, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const FILETIME ft = U64ToFileTime(ticks);
    const bool ok = SetFileTime(h, nullptr, nullptr, &ft);
    CloseHandle(h);
    return ok;
}

/// Loads the manifest, then compares each listed file that exists with the right size, counting and
/// optionally repairing the ones whose timestamp drifted.
PatchIndexResult PatchIndex_Check(const wchar_t* installDir, const bool applyFix) {
    PatchIndexResult result = {.status = PATCH_INDEX_MISSING, .checked = 0, .drifted = 0, .fixed = 0};

    wchar_t root[MAX_PATH], patchDir[MAX_PATH], manifestPath[MAX_PATH];
    InstallPath_Normalize(installDir, root, MAX_PATH);
    if (!InstallPath_Join(patchDir, MAX_PATH, root, L"Patch") ||
        !InstallPath_Join(manifestPath, MAX_PATH, patchDir, L"Patch.index")) {
        return result;
    }

    // 1. read and locate the file table
    size_t size = 0;
    uint8_t* data = LoadManifest(manifestPath, &size);
    if (!data) return result;

    FileTable table;
    if (!LocateFileTable(data, size, &table)) {
        free(data);
        result.status = PATCH_INDEX_INVALID;
        return result;
    }

    // 2. check each listed file
    result.status = PATCH_INDEX_OK;
    for (uint32_t i = 0; i < table.fileCount; i++) {
        wchar_t target[MAX_PATH];
        ULONGLONG wantTime, wantSize;
        if (!ResolveRecord(&table, i, patchDir, target, MAX_PATH, &wantTime, &wantSize)) continue;

        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (!GetFileAttributesExW(target, GetFileExInfoStandard, &fad)) continue;
        if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;

        // A size mismatch means a timestamp-only comparison would be misleading.
        const ULONGLONG actualSize = ((ULONGLONG)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
        if (actualSize != wantSize) continue;

        result.checked++;
        const ULONGLONG actual = FileTimeToU64(&fad.ftLastWriteTime);
        const ULONGLONG diff = wantTime >= actual ? wantTime - actual : actual - wantTime;
        if (diff <= DRIFT_TOLERANCE_TICKS) continue;

        result.drifted++;
        if (applyFix && SetLastWriteTime(target, wantTime)) result.fixed++;
    }

    free(data);
    return result;
}
