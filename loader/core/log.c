/* log.c: the loader's folder and its log. */
#include "om.h"
#include <stdarg.h>
#include <stdio.h>

wchar_t om_game_dir[MAX_PATH], om_dir[MAX_PATH];
static CRITICAL_SECTION g_cs;
static HANDLE g_file = INVALID_HANDLE_VALUE;
static DWORD g_t0;

const wchar_t *om_path(const wchar_t *name)
{
    static wchar_t buf[8][MAX_PATH]; static volatile LONG k;
    wchar_t *p = buf[InterlockedIncrement(&k) & 7];
    _snwprintf(p, MAX_PATH - 1, L"%ls%ls", om_dir, name);
    return p;
}

void om_log(const char *fmt, ...)
{
    char b[1024]; DWORD w;
    if (g_file == INVALID_HANDLE_VALUE) return;
    int n = snprintf(b, 16, "%7lu ", (unsigned long)(GetTickCount() - g_t0));
    va_list ap;
    va_start(ap, fmt);
    int m = vsnprintf(b + n, sizeof b - n - 2, fmt, ap);
    va_end(ap);
    n += m < 0 || m > (int)sizeof b - n - 3 ? (int)sizeof b - n - 3 : m;
    b[n++] = '\r'; b[n++] = '\n';
    EnterCriticalSection(&g_cs);
    WriteFile(g_file, b, n, &w, NULL);
    LeaveCriticalSection(&g_cs);
}

static int start_in(const wchar_t *dir)
{
    lstrcpynW(om_dir, dir, MAX_PATH);
    CreateDirectoryW(om_dir, NULL);
    MoveFileExW(om_path(L"openmare.log"), om_path(L"openmare.previous.log"), MOVEFILE_REPLACE_EXISTING);
    g_file = CreateFileW(om_path(L"openmare.log"), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    return g_file != INVALID_HANDLE_VALUE;
}

void om_log_open(HMODULE self)
{
    wchar_t p[MAX_PATH], exe[MAX_PATH];
    InitializeCriticalSection(&g_cs);
    g_t0 = GetTickCount();
    GetModuleFileNameW(self, om_game_dir, MAX_PATH);
    wchar_t *e = om_game_dir;
    for (wchar_t *q = om_game_dir; *q; q++) if (*q == L'\\') e = q + 1;
    *e = 0;
    if (e - om_game_dir > 10 && !_wcsicmp(e - 10, L"\\openmare\\")) e[-9] = 0;                /* under Proton this is openmare\openmare.dll (Patrician3.exe.manifest) */
    _snwprintf(p, MAX_PATH - 1, L"%lsopenmare\\", om_game_dir);
    if (!start_in(p)) {                                 /* a folder the player may not write to */
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH - 16);
        if (n && n < MAX_PATH - 16) { lstrcatW(p, L"\\OpenMare\\"); start_in(p); }
    }
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    RTL_OSVERSIONINFOW v = { .dwOSVersionInfoSize = sizeof v };
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    LONG (WINAPI *ver)(RTL_OSVERSIONINFOW *) = (void *)GetProcAddress(nt, "RtlGetVersion");
    const char *(__cdecl *wine)(void) = (void *)GetProcAddress(nt, "wine_get_version");
    if (ver) ver(&v);
    const wchar_t *x = exe;                             /* names only: a log that is sent to somebody holds no folder of the player */
    for (const wchar_t *q = exe; *q; q++) if (*q == L'\\') x = q + 1;
    om_log("OpenMare mod loader " OM_VERSION ", %ls, Windows %lu.%lu.%lu%s%s", x, v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, wine ? ", wine " : "", wine ? wine() : "");
}
