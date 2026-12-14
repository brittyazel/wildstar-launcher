// patchindex_check.h - Patch.index timestamp check
//
// Reads the WildStar Patch.index manifest and compares the timestamps of the Patch\*.index
// files with it, optionally repairing the ones that drifted. Parsing only: no UI code.
//
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of Wildstar Launcher. See the LICENSE file in the repository root.

#ifndef WSL_PATCHINDEX_CHECK_H
#define WSL_PATCHINDEX_CHECK_H

#include "common.h"

/// Whether the manifest could be read.
typedef enum {
    PATCH_INDEX_OK, ///< The manifest was parsed; the counts in the result are valid.
    PATCH_INDEX_MISSING, ///< `Patch\Patch.index` is absent or unreadable.
    PATCH_INDEX_INVALID ///< The manifest is present but its layout is not understood.
} PatchIndexStatus;

/// What a check found.
typedef struct {
    PatchIndexStatus status; ///< Look at this first; the counts mean nothing unless it is OK.
    int checked; ///< `Patch\*.index` files whose size matched the manifest.
    int drifted; ///< Checked files whose timestamp differs from the manifest by more than 2 seconds.
    int fixed; ///< Drifted files that were rewritten (only when `applyFix` was set).
} PatchIndexResult;

/// Call to compare the `Patch\*.index` timestamps with the `Patch.index` manifest under an install folder.
/// With `applyFix`, each drifted file is rewritten to the manifest's timestamp; compare `fixed` with `drifted`
/// to see whether every repair worked.
///
/// @param installDir  The install folder (normalized here, so a `Client64` or `Patch` path is also fine).
/// @param applyFix    true to repair drifted files, false to only count them.
/// @return The status and counts.
PatchIndexResult PatchIndex_Check(const wchar_t* installDir, bool applyFix);

#endif
