#ifndef WSL_COMMON_H
#define WSL_COMMON_H

// Shared Win32 setup: every translation unit builds as Unicode.
#ifndef UNICODE
#define UNICODE
#endif

#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>

#endif
