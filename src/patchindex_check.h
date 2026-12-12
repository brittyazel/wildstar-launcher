#ifndef WSL_PATCHINDEX_CHECK_H
#define WSL_PATCHINDEX_CHECK_H

#include "common.h"

typedef enum {
    PATCH_INDEX_OK,       // manifest parsed; counts below are valid
    PATCH_INDEX_MISSING,  // Patch\Patch.index absent or unreadable
    PATCH_INDEX_INVALID   // manifest present but its layout is not understood
} PatchIndexStatus;

typedef struct {
    PatchIndexStatus status;
    int checked;  // Patch\*.index files whose size matched the manifest
    int drifted;  // checked files whose timestamp differs by more than 2 seconds
    int fixed;    // drifted files successfully rewritten (only when applyFix)
} PatchIndexResult;

// Compare Patch\*.index timestamps with the Patch.index manifest under the
// given install directory. With applyFix, drifted files are rewritten to the
// manifest timestamp.
PatchIndexResult PatchIndex_Check(const wchar_t *installDir, BOOL applyFix);

#endif
