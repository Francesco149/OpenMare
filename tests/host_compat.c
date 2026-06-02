/*
 * host_compat.c — POSIX implementations of the Win32 surface used by
 * src/glcfg.c + tests/test_glcfg.c.  Built only by tests/Makefile
 * (HOST gcc + ASan + UBSan); the mingw build for production never
 * sees this file.
 *
 * Coverage rationale: each function below is called by glcfg.c or
 * test_glcfg.c.  Anything not in this file is a deliberate gap — add
 * here when the test suite genuinely needs it, not pre-emptively.
 *
 * Buffer-size semantics match the real Win32 APIs because the
 * production code under test relies on them.  In particular:
 *   - GetCurrentDirectoryA returns 0 on failure, "required size INCLUDING
 *     terminator" if the buffer is too small, "length EXCLUDING terminator"
 *     on success.  glcfg.c keys on `n == 0 || n >= out_sz`.
 *   - GetPrivateProfileStringA returns "chars copied EXCLUDING terminator"
 *     on success.
 *   - GetPrivateProfileIntA returns the default if the key is absent OR
 *     if the value isn't a valid signed integer.
 */
#include "host_inc/windows.h"
#include "host_inc/direct.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

DWORD GetCurrentDirectoryA(DWORD nBufferLength, char *lpBuffer)
{
    if (!lpBuffer || nBufferLength == 0) {
        /* Real Win32 returns "required size including terminator" here;
         * we approximate with PATH_MAX since we don't have a cheap way
         * to know the cwd length without calling getcwd. */
        return 4096;
    }
    if (getcwd(lpBuffer, nBufferLength) == NULL) {
        return 0;  /* errno set; glcfg.c falls back to "<name>" */
    }
    size_t len = strlen(lpBuffer);
    /* Append a trailing '/' so glcfg.c's cwd_path (which appends '\\'
     * unconditionally when the buffer doesn't already end in '\\' or
     * '/') leaves the path as-is.  On real Win32 the cwd has no
     * trailing separator and glcfg.c appends '\\'; on POSIX that would
     * produce "/tmp/.../\\gl.cfg" which fopen rejects.  Pre-adding the
     * POSIX separator here is the smallest patch that keeps glcfg.c
     * untouched. */
    if (len + 1 < nBufferLength && lpBuffer[len - 1] != '/') {
        lpBuffer[len++] = '/';
        lpBuffer[len] = '\0';
    }
    return (DWORD)len;
}

DWORD GetTempPathA(DWORD nBufferLength, char *lpBuffer)
{
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !*tmp) tmp = "/tmp";
    size_t len = strlen(tmp);
    /* Real Win32 GetTempPathA guarantees a trailing '\\' (or '/').
     * Match that so test_glcfg.c's `sprintf("%sopenmare-...", tmp, pid)`
     * doesn't run together. */
    int need_sep = (len > 0 && tmp[len - 1] != '/');
    DWORD required = (DWORD)(len + (need_sep ? 1 : 0) + 1);
    if (nBufferLength < required) return required;
    memcpy(lpBuffer, tmp, len);
    if (need_sep) { lpBuffer[len++] = '/'; }
    lpBuffer[len] = '\0';
    return (DWORD)len;
}

DWORD GetCurrentProcessId(void)
{
    return (DWORD)getpid();
}

BOOL SystemParametersInfoA(UINT uiAction, UINT uiParam, void *pvParam,
                           UINT fWinIni)
{
    (void)uiAction; (void)uiParam; (void)fWinIni;
    /* Stub: report "feature query failed" → glcfg.c skips the
     * screensaver / lowpower assignment, defaults stay zero.  Tests
     * don't depend on the actual screensaver state. */
    if (pvParam) *(UINT *)pvParam = 0;
    return 0;
}

/* ──────── INI-file parsing ──────────────────────────────────────────
 *
 * Both GetPrivateProfileIntA / GetPrivateProfileStringA scan an INI
 * file for `[section]` then `key=value`.  Real Win32 has a bunch of
 * quirks (case-insensitive section/key match, trimming, empty-value
 * handling, comment characters, double-quote stripping).  We implement
 * what glcfg.c actually exercises:
 *   - case-insensitive section + key match
 *   - leading/trailing whitespace trim on key and value
 *   - `;` and `#` comments (whole-line)
 *   - return default when file/section/key absent
 *   - empty file = default
 *
 * No support yet for double-quoted values, multi-line values, or BOM
 * handling — extend if a test needs it.
 */

static int ieq(const char *a, const char *b)
{
    return strcasecmp(a, b) == 0;
}

static char *lstrip(char *s)
{
    while (*s && isspace((unsigned char)*s)) s++;
    return s;
}

static void rstrip(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
}

/* Walk fp looking for [section] / key=. If found, write the trimmed
 * value into out (truncated to out_sz-1 chars + NUL).  Returns the
 * number of chars written (excl. NUL), or -1 if not found. */
static long ini_lookup(FILE *fp, const char *section, const char *key,
                       char *out, size_t out_sz)
{
    char line[4096];
    int in_section = 0;
    while (fgets(line, sizeof line, fp)) {
        char *p = lstrip(line);
        if (*p == '\0' || *p == ';' || *p == '#') continue;
        if (*p == '[') {
            /* Section header */
            char *end = strchr(p + 1, ']');
            if (!end) continue;
            *end = '\0';
            char *name = lstrip(p + 1);
            rstrip(name);
            in_section = ieq(name, section);
            continue;
        }
        if (!in_section) continue;
        char *eq = strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = p;
        rstrip(k);
        if (!ieq(k, key)) continue;
        char *v = lstrip(eq + 1);
        rstrip(v);
        if (!out || out_sz == 0) return (long)strlen(v);
        size_t n = strlen(v);
        if (n >= out_sz) n = out_sz - 1;
        memcpy(out, v, n);
        out[n] = '\0';
        return (long)n;
    }
    return -1;
}

UINT GetPrivateProfileIntA(const char *lpAppName, const char *lpKeyName,
                           int nDefault, const char *lpFileName)
{
    FILE *fp = fopen(lpFileName, "r");
    if (!fp) return (UINT)nDefault;
    char buf[64];
    long n = ini_lookup(fp, lpAppName, lpKeyName, buf, sizeof buf);
    fclose(fp);
    if (n < 0) return (UINT)nDefault;
    char *endp = NULL;
    long v = strtol(buf, &endp, 10);
    if (endp == buf) return (UINT)nDefault;
    return (UINT)v;
}

DWORD GetPrivateProfileStringA(const char *lpAppName, const char *lpKeyName,
                               const char *lpDefault, char *lpReturnedString,
                               DWORD nSize, const char *lpFileName)
{
    if (!lpReturnedString || nSize == 0) return 0;
    FILE *fp = fopen(lpFileName, "r");
    long n = -1;
    if (fp) {
        n = ini_lookup(fp, lpAppName, lpKeyName, lpReturnedString, nSize);
        fclose(fp);
    }
    if (n < 0) {
        const char *d = lpDefault ? lpDefault : "";
        size_t dn = strlen(d);
        if (dn >= nSize) dn = nSize - 1;
        memcpy(lpReturnedString, d, dn);
        lpReturnedString[dn] = '\0';
        return (DWORD)dn;
    }
    return (DWORD)n;
}

int _mkdir(const char *path) { return mkdir(path, 0700); }
int _chdir(const char *path) { return chdir(path); }
int _rmdir(const char *path) { return rmdir(path); }

/* ──────── USER32 rect helpers (src/view.c) ─────────────────────────
 * Win32-faithful: SetRectEmpty zeroes all edges; IsRectEmpty is true
 * when the rect has no area (width<=0 or height<=0). view.c's dirty-rect
 * bookkeeping relies on exactly these semantics. */
BOOL SetRectEmpty(LPRECT lprc)
{
    if (!lprc) return FALSE;
    lprc->left = lprc->top = lprc->right = lprc->bottom = 0;
    return TRUE;
}

BOOL IsRectEmpty(const RECT *lprc)
{
    if (!lprc) return TRUE;
    return (lprc->right <= lprc->left) || (lprc->bottom <= lprc->top);
}
