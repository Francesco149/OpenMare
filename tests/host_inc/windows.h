/*
 * host_inc/windows.h — minimal Win32 surface for the HOST gcc test
 * build (tests/Makefile).
 *
 * The mingw build (src/Makefile) does NOT see this file; it uses the
 * real mingw-w64 windows.h.  This shim is on the include path only
 * when building under `make -C tests run`, so production code is
 * untouched.
 *
 * Goal: let `src/glcfg.c` + `tests/test_glcfg.c` compile + run on
 * Linux under ASan + UBSan with zero source changes.  We only stub the
 * surface those two files actually touch:
 *
 *   types  — DWORD, UINT, BOOL, BYTE, WORD, LONG, LPVOID, HANDLE, HKEY,
 *            HMODULE, RECT/LPRECT, POINT
 *   macros — MAX_PATH, TRUE / FALSE, WINAPI / CALLBACK, WIN32_LEAN_AND_MEAN
 *   funcs  — GetCurrentDirectoryA, GetPrivateProfileIntA,
 *            GetPrivateProfileStringA, GetTempPathA,
 *            GetCurrentProcessId, SystemParametersInfoA, _stricmp,
 *            SetRectEmpty, IsRectEmpty
 *   consts — SPI_GETSCREENSAVEACTIVE, SPI_GETLOWPOWERACTIVE
 *
 * Anything else triggers a real compile error — that's intentional.
 * If a new test pulls in more Win32 surface, extend this header
 * deliberately rather than smuggling a corner of Win32 into the host
 * test runner.
 */
#ifndef OPENMARE_HOST_INC_WINDOWS_H
#define OPENMARE_HOST_INC_WINDOWS_H

#include <stdint.h>
#include <stddef.h>
#include <strings.h>   /* strcasecmp */

#ifdef __cplusplus
extern "C" {
#endif

#define WIN32_LEAN_AND_MEAN
#define WINAPI
#define CALLBACK
#define MAX_PATH 260

typedef uint32_t DWORD;
typedef uint32_t UINT;
typedef int      BOOL;
typedef uint8_t  BYTE;
typedef uint16_t WORD;
typedef int32_t  LONG;
typedef void *   LPVOID;
typedef void *   HANDLE;
typedef void *   HMODULE;
typedef void *   HKEY;

/* GDI RECT / POINT — layout matches the real Win32 headers (4 LONGs /
 * 2 LONGs) so a future merge with a Windows build is a no-op. */
typedef struct tagRECT { LONG left, top, right, bottom; } RECT, *LPRECT;
typedef struct tagPOINT { LONG x, y; } POINT, *LPPOINT;

#define TRUE  1
#define FALSE 0

/* SystemParametersInfoA uiAction codes that glcfg.c reads.  Values
 * match the real Win32 headers so a future merge with a Windows build
 * is a no-op. */
#define SPI_GETSCREENSAVEACTIVE 0x0010
#define SPI_GETLOWPOWERACTIVE   0x0053

/* Implemented in tests/host_compat.c. */
DWORD GetCurrentDirectoryA(DWORD nBufferLength, char *lpBuffer);
UINT  GetPrivateProfileIntA(const char *lpAppName, const char *lpKeyName,
                            int nDefault, const char *lpFileName);
DWORD GetPrivateProfileStringA(const char *lpAppName, const char *lpKeyName,
                               const char *lpDefault, char *lpReturnedString,
                               DWORD nSize, const char *lpFileName);
DWORD GetTempPathA(DWORD nBufferLength, char *lpBuffer);
DWORD GetCurrentProcessId(void);
BOOL  SystemParametersInfoA(UINT uiAction, UINT uiParam, void *pvParam,
                            UINT fWinIni);

/* USER32 rect helpers used by src/view.c. Win32 semantics:
 *   SetRectEmpty — zero all four edges, return TRUE.
 *   IsRectEmpty  — TRUE iff width<=0 or height<=0 (right<=left || bottom<=top). */
BOOL  SetRectEmpty(LPRECT lprc);
BOOL  IsRectEmpty(const RECT *lprc);

/* MSVC-flavoured case-insensitive compare — POSIX has strcasecmp(3). */
#define _stricmp strcasecmp

#ifdef __cplusplus
}
#endif

#endif /* OPENMARE_HOST_INC_WINDOWS_H */
