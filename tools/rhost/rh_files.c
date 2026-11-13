/* rh_files.c — hermetic file overlay for retail Patrician 3 (copy-on-write into the run dir).
 *
 * The game dir stays pristine and is never written. Every retail file API that names a path
 * inside the game dir (or a relative one — cwd is the game dir) resolves through:
 *   read  : <rundir>\disk\rel if it exists, else <gamedir>\rel (unless whited-out)
 *   write : <rundir>\disk\rel (copied from the game dir first when the open keeps content)
 * <rundir>\disk holds nothing but the game's own files, so it IS the run's disk state: what a
 * scenario stages there (its savefile blob) is what retail starts with, and what is there at exit
 * (the saves, P2.CFG) is what a chained scenario starts from (rhost.py endsave / record --from).
 * Whited-out unless the run dir provides them: the saves under save\ (a run sees only the save
 * its scenario stages). Directory listings (FindFirstFileA: the load menu's save list) merge both
 * layers, sorted like NTFS orders them. P2.cfg goes through GetPrivateProfile*A, which opens the
 * file inside kernel32: those resolve here too.
 *
 * Time: every file time retail can see is a pure function of the run — game files report a fixed
 * epoch, a file written by the run reports the virtual clock of its last write-open (the load
 * menu shows save dates). FileTimeToLocalFileTime is the identity (the zone is UTC, rhost.c).
 * Volume / drive queries (GetVolumeInformationA, GetDriveTypeA, GetLogicalDriveStringsA) answer
 * a fixed C:\-only machine. (openrecet origin, via OpenSummoners.) */
#include "rhost.h"

static char G[MAX_PATH], R[MAX_PATH];
static size_t GL;
static char g_white[64][96]; static int g_nwhite;         /* exact game-relative paths deleted */
static const char *g_white_prefix[] = { "save\\" };
static long g_nopen;
static uint32_t g_gen = 1;                                  /* bumped by every change to the overlay (savestates) */
void rh_files_dirty(void) { g_gen++; }

static int prefix_white(const char *rel)
{
    for (size_t i = 0; i < sizeof g_white_prefix / sizeof *g_white_prefix; i++)
        if (!_strnicmp(rel, g_white_prefix[i], strlen(g_white_prefix[i]))) return 1;
    return 0;
}
static int is_white(const char *rel)
{
    for (int i = 0; i < g_nwhite; i++) if (!_stricmp(g_white[i], rel)) return 1;
    return prefix_white(rel);
}
static void unwhite(const char *rel)
{
    for (int i = 0; i < g_nwhite; i++) if (!_stricmp(g_white[i], rel)) { strcpy(g_white[i], g_white[--g_nwhite]); return; }
}

/* path → game-relative part. Returns 1 if inside the game dir. */
static int game_rel(const char *path, char *rel, size_t n)
{
    char full[MAX_PATH];
    if (!path || !*path) return 0;
    if (!GetFullPathNameA(path, sizeof full, full, NULL)) return 0;   /* relative → cwd (= game dir) */
    if (_strnicmp(full, G, GL) || (full[GL] != '\\' && full[GL] != 0)) return 0;
    const char *r = full + GL; while (*r == '\\') r++;
    snprintf(rel, n, "%s", r);
    return 1;
}
static int exists(const char *p) { DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static void mkparents(const char *p)
{
    char t[MAX_PATH]; snprintf(t, sizeof t, "%s", p);
    for (char *s = t + strlen(R) + 1; *s; s++) if (*s == '\\') { *s = 0; CreateDirectoryA(t, NULL); *s = '\\'; }
}

/* ---- virtual file times: rel path (upper-cased) → virtual ms of the last write-open ---- */
static struct { char rel[96]; uint32_t vms; } g_wt[256]; static int g_nwt;
static void wt_touch(const char *rel)
{
    for (int i = 0; i < g_nwt; i++) if (!_stricmp(g_wt[i].rel, rel)) { g_wt[i].vms = rh_vnow(); return; }
    if (g_nwt < 256) { snprintf(g_wt[g_nwt].rel, sizeof g_wt[0].rel, "%s", rel); g_wt[g_nwt++].vms = rh_vnow(); }
}
/* 2003-09-02 09:56:44 UTC (Patrician3.exe's link time) as the epoch of every untouched file */
#define FT_EPOCH 0x01C3713883CF1600ull
static FILETIME ft_of(const char *rel)
{
    uint64_t t = FT_EPOCH;
    for (int i = 0; i < g_nwt; i++) if (!_stricmp(g_wt[i].rel, rel)) { t += (uint64_t)g_wt[i].vms * 10000ull; break; }
    FILETIME f = { (DWORD)t, (DWORD)(t >> 32) };
    return f;
}
/* real handle → game-relative path (GetFileTime) */
static struct { HANDLE h; char rel[96]; } g_hp[64];
static void hp_set(HANDLE h, const char *rel)
{
    for (int i = 0; i < 64; i++) if (!g_hp[i].h || g_hp[i].h == h) { g_hp[i].h = h; snprintf(g_hp[i].rel, sizeof g_hp[i].rel, "%s", rel); return; }
}
static const char *hp_get(HANDLE h) { for (int i = 0; i < 64; i++) if (g_hp[i].h == h) return g_hp[i].rel; return NULL; }

/* resolve for read (want_write=0) or write (1; keep=1 → copy-on-write) */
static const char *resolve(const char *path, int want_write, int keep, char *out, size_t n)
{
    char rel[MAX_PATH];
    if (!G[0] || !game_rel(path, rel, sizeof rel) || !rel[0]) return path;
    char rp[MAX_PATH], gp[MAX_PATH];
    snprintf(rp, sizeof rp, "%s\\%s", R, rel);
    snprintf(gp, sizeof gp, "%s\\%s", G, rel);
    if (want_write) {
        g_gen++;
        mkparents(rp);
        if (keep && !exists(rp) && !is_white(rel) && exists(gp)) CopyFileA(gp, rp, TRUE);
        unwhite(rel);
        wt_touch(rel);
        snprintf(out, n, "%s", rp);
    } else if (exists(rp)) snprintf(out, n, "%s", rp);
    else if (is_white(rel)) snprintf(out, n, "%s", rp);    /* → not found */
    else snprintf(out, n, "%s", gp);
    return out;
}
const char *rh_files_resolve(const char *path, int want_write, char *out, size_t n)
{ return resolve(path, want_write, 0, out, n); }

static HANDLE WINAPI my_CreateFileA(LPCSTR p, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD fl, HANDLE tmpl)
{
    int w = (acc & (GENERIC_WRITE | FILE_WRITE_DATA | FILE_APPEND_DATA)) || disp == CREATE_ALWAYS ||
            disp == CREATE_NEW || disp == TRUNCATE_EXISTING;
    int keep = disp == OPEN_EXISTING || disp == OPEN_ALWAYS;
    char buf[MAX_PATH], rel[MAX_PATH];
    const char *q = resolve(p, w, keep, buf, sizeof buf);
    HANDLE h = CreateFileA(q, acc, share, sa, disp, fl, tmpl);
    g_nopen++;
    if (h != INVALID_HANDLE_VALUE && game_rel(p, rel, sizeof rel)) hp_set(h, rel);
    if (O.log_files) rh_log("file %s %s -> %s = %s (f%u)\n", w ? "W" : "R", p, q, h == INVALID_HANDLE_VALUE ? "FAIL" : "ok", g_frame);
    return h;
}
static BOOL WINAPI my_DeleteFileA(LPCSTR p)
{
    char rel[MAX_PATH];
    if (!game_rel(p, rel, sizeof rel)) return DeleteFileA(p);
    char rp[MAX_PATH], gp[MAX_PATH];
    snprintf(rp, sizeof rp, "%s\\%s", R, rel); snprintf(gp, sizeof gp, "%s\\%s", G, rel);
    BOOL had = exists(rp) || (!is_white(rel) && exists(gp));
    DeleteFileA(rp);
    g_gen++;
    if (g_nwhite < 64 && !is_white(rel)) snprintf(g_white[g_nwhite++], 96, "%s", rel);
    if (O.log_files) rh_log("delete %s (f%u)\n", p, g_frame);
    if (!had) { SetLastError(ERROR_FILE_NOT_FOUND); return FALSE; }
    return TRUE;
}
static DWORD WINAPI my_GetFileAttributesA(LPCSTR p)
{
    char rel[MAX_PATH];
    if (!game_rel(p, rel, sizeof rel)) return GetFileAttributesA(p);
    char rp[MAX_PATH], gp[MAX_PATH];
    snprintf(rp, sizeof rp, "%s\\%s", R, rel); snprintf(gp, sizeof gp, "%s\\%s", G, rel);
    DWORD a = GetFileAttributesA(rp);
    if (a == INVALID_FILE_ATTRIBUTES && !is_white(rel)) a = GetFileAttributesA(rel[0] ? gp : G);
    if (a == INVALID_FILE_ATTRIBUTES) SetLastError(ERROR_FILE_NOT_FOUND);
    else a &= FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM;
    return a ? a : FILE_ATTRIBUTE_NORMAL;
}
static BOOL WINAPI my_CreateDirectoryA(LPCSTR p, LPSECURITY_ATTRIBUTES sa)
{
    char rel[MAX_PATH];
    if (!game_rel(p, rel, sizeof rel)) return CreateDirectoryA(p, sa);
    char rp[MAX_PATH]; snprintf(rp, sizeof rp, "%s\\%s", R, rel);
    mkparents(rp);
    CreateDirectoryA(rp, sa);
    g_gen++;
    char gp[MAX_PATH]; snprintf(gp, sizeof gp, "%s\\%s", G, rel);
    DWORD ga = GetFileAttributesA(gp);
    if (ga != INVALID_FILE_ATTRIBUTES && (ga & FILE_ATTRIBUTE_DIRECTORY)) { SetLastError(ERROR_ALREADY_EXISTS); return FALSE; }
    return TRUE;
}
static BOOL WINAPI my_GetFileTime(HANDLE h, LPFILETIME c, LPFILETIME a, LPFILETIME w)
{
    const char *rel = hp_get(h);
    if (!rel) return GetFileTime(h, c, a, w);
    FILETIME t = ft_of(rel);
    if (c) *c = t;
    if (a) *a = t;
    if (w) *w = t;
    return TRUE;
}

/* ---- directory listing over the two layers ---- */
#define FIND_BASE 0x7D800000u
typedef struct { int n, at; WIN32_FIND_DATAA *e; } find_t;
static find_t g_find[32];
static int cmp_find(const void *a, const void *b)
{
    const char *x = ((const WIN32_FIND_DATAA *)a)->cFileName, *y = ((const WIN32_FIND_DATAA *)b)->cFileName;
    return _stricmp(x, y);
}
static void add_dir(find_t *f, int *cap, const char *dir, const char *pat, const char *reldir, int run_layer)
{
    char q[MAX_PATH]; snprintf(q, sizeof q, "%s\\%s", dir, pat);
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA(q, &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        char rel[MAX_PATH]; snprintf(rel, sizeof rel, "%s%s%s", reldir, *reldir ? "\\" : "", d.cFileName);
        if (!run_layer && is_white(rel)) continue;
        int dup = 0;
        for (int i = 0; i < f->n; i++) if (!_stricmp(f->e[i].cFileName, d.cFileName)) dup = 1;
        if (dup) continue;
        if (f->n == *cap) { *cap = *cap ? *cap * 2 : 32; f->e = realloc(f->e, *cap * sizeof *f->e); }
        /* a fresh zeroed record: kernel32 writes cFileName only up to its NUL, so d's tail (and
         * cAlternateFileName, dwReserved*) is stale HOST stack — e.g. the "%s%s%s" pointer of the
         * snprintf above — and retail copies the whole struct into its heap: a rhost rebuild
         * moved that pointer and changed every scenario's state_sem */
        WIN32_FIND_DATAA e = {0};
        FILETIME t = ft_of(rel);
        e.ftCreationTime = e.ftLastAccessTime = e.ftLastWriteTime = t;
        e.dwFileAttributes = d.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM);
        if (!e.dwFileAttributes) e.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
        e.nFileSizeHigh = d.nFileSizeHigh; e.nFileSizeLow = d.nFileSizeLow;
        snprintf(e.cFileName, sizeof e.cFileName, "%s", d.cFileName);
        f->e[f->n++] = e;
    } while (FindNextFileA(h, &d));
    FindClose(h);
}
static HANDLE WINAPI my_FindFirstFileA(LPCSTR p, LPWIN32_FIND_DATAA out)
{
    char rel[MAX_PATH];
    if (!game_rel(p, rel, sizeof rel)) return FindFirstFileA(p, out);
    int k = 0; while (k < 32 && g_find[k].e) k++;
    if (k == 32) rh_fatal("rh_files: more than 32 open directory searches");
    char reldir[MAX_PATH], pat[MAX_PATH];
    char *sl = strrchr(rel, '\\');
    if (sl) { *sl = 0; snprintf(reldir, sizeof reldir, "%s", rel); snprintf(pat, sizeof pat, "%s", sl + 1); }
    else { reldir[0] = 0; snprintf(pat, sizeof pat, "%s", rel); }
    char rd[MAX_PATH], gd[MAX_PATH];
    snprintf(rd, sizeof rd, "%s%s%s", R, *reldir ? "\\" : "", reldir);
    snprintf(gd, sizeof gd, "%s%s%s", G, *reldir ? "\\" : "", reldir);
    find_t *f = &g_find[k]; int cap = 0;
    f->n = f->at = 0; f->e = NULL;
    add_dir(f, &cap, rd, pat, reldir, 1);
    add_dir(f, &cap, gd, pat, reldir, 0);
    if (O.log_files) rh_log("find %s -> %d entries (f%u)\n", p, f->n, g_frame);
    if (!f->n) { free(f->e); f->e = NULL; SetLastError(ERROR_FILE_NOT_FOUND); return INVALID_HANDLE_VALUE; }
    qsort(f->e, f->n, sizeof *f->e, cmp_find);
    *out = f->e[f->at++];
    return (HANDLE)(uintptr_t)(FIND_BASE + 4u * k);
}
static find_t *find_of(HANDLE h)
{
    uint32_t v = (uint32_t)(uintptr_t)h;
    if (v < FIND_BASE || v >= FIND_BASE + 4u * 32 || (v & 3)) return NULL;
    find_t *f = &g_find[(v - FIND_BASE) >> 2];
    return f->e ? f : NULL;
}
static BOOL WINAPI my_FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA out)
{
    find_t *f = find_of(h);
    if (!f) return FindNextFileA(h, out);
    if (f->at >= f->n) { SetLastError(ERROR_NO_MORE_FILES); return FALSE; }
    *out = f->e[f->at++];
    return TRUE;
}
static BOOL WINAPI my_FindClose(HANDLE h)
{
    find_t *f = find_of(h);
    if (!f) return FindClose(h);
    free(f->e); f->e = NULL; f->n = f->at = 0;
    return TRUE;
}

/* ---- private profiles (P2.cfg): kernel32 opens the file itself ---- */
static DWORD WINAPI my_GetPrivateProfileStringA(LPCSTR app, LPCSTR key, LPCSTR def, LPSTR out, DWORD n, LPCSTR file)
{
    char buf[MAX_PATH];
    return GetPrivateProfileStringA(app, key, def, out, n, file ? resolve(file, 0, 0, buf, sizeof buf) : file);
}
static UINT WINAPI my_GetPrivateProfileIntA(LPCSTR app, LPCSTR key, INT def, LPCSTR file)
{
    char buf[MAX_PATH];
    return GetPrivateProfileIntA(app, key, def, file ? resolve(file, 0, 0, buf, sizeof buf) : file);
}
static BOOL WINAPI my_WritePrivateProfileStringA(LPCSTR app, LPCSTR key, LPCSTR val, LPCSTR file)
{
    char buf[MAX_PATH];
    if (O.log_files) rh_log("profile write [%s] %s=%s %s (f%u)\n", app ? app : "", key ? key : "", val ? val : "", file ? file : "", g_frame);
    return WritePrivateProfileStringA(app, key, val, file ? resolve(file, 1, 1, buf, sizeof buf) : file);
}

/* ---- the machine: one fixed drive, fixed volume identity, UTC ---- */
static BOOL WINAPI my_GetVolumeInformationA(LPCSTR root, LPSTR name, DWORD nn, LPDWORD serial, LPDWORD maxc, LPDWORD fl, LPSTR fs, DWORD fsn)
{
    (void)root;
    if (name && nn) snprintf(name, nn, "OPENMARE");
    if (serial) *serial = 0x0e3a2003u;
    if (maxc) *maxc = 255;
    if (fl) *fl = 0x0002002fu;
    if (fs && fsn) snprintf(fs, fsn, "NTFS");
    return TRUE;
}
static UINT WINAPI my_GetDriveTypeA(LPCSTR root)
{ return root && (root[0] == 'C' || root[0] == 'c') ? DRIVE_FIXED : DRIVE_NO_ROOT_DIR; }
static DWORD WINAPI my_GetLogicalDriveStringsA(DWORD n, LPSTR buf)
{
    static const char d[] = "C:\\\0";
    if (n < sizeof d) return sizeof d;
    memcpy(buf, d, sizeof d);
    return sizeof d - 1;
}
static BOOL WINAPI my_FileTimeToLocalFileTime(const FILETIME *in, LPFILETIME out) { *out = *in; return TRUE; }
static DWORD WINAPI my_GetCurrentDirectoryA(DWORD n, LPSTR buf)
{
    size_t l = strlen(G);
    if (n <= l) return (DWORD)l + 1;
    memcpy(buf, G, l + 1);
    return (DWORD)l;
}

void rh_files_install(void)
{
    GetFullPathNameA(O.gamedir, sizeof G, G, NULL);
    GetFullPathNameA(O.rundir, sizeof R, R, NULL);
    for (size_t l = strlen(G); l && G[l - 1] == '\\'; ) G[--l] = 0;
    for (size_t l = strlen(R); l && R[l - 1] == '\\'; ) R[--l] = 0;
    GL = strlen(G);
    CreateDirectoryA(R, NULL);
    snprintf(R + strlen(R), sizeof R - strlen(R), "\\disk");   /* the game's files only (header) */
    CreateDirectoryA(R, NULL);
    iat_override("CreateFileA", my_CreateFileA);
    iat_override("DeleteFileA", my_DeleteFileA);
    iat_override("GetFileAttributesA", my_GetFileAttributesA);
    iat_override("CreateDirectoryA", my_CreateDirectoryA);
    iat_override("GetFileTime", my_GetFileTime);
    iat_override("FindFirstFileA", my_FindFirstFileA);
    iat_override("FindNextFileA", my_FindNextFileA);
    iat_override("FindClose", my_FindClose);
    iat_override("GetPrivateProfileStringA", my_GetPrivateProfileStringA);
    iat_override("GetPrivateProfileIntA", my_GetPrivateProfileIntA);
    iat_override("WritePrivateProfileStringA", my_WritePrivateProfileStringA);
    iat_override("GetVolumeInformationA", my_GetVolumeInformationA);
    iat_override("GetDriveTypeA", my_GetDriveTypeA);
    iat_override("GetLogicalDriveStringsA", my_GetLogicalDriveStringsA);
    iat_override("FileTimeToLocalFileTime", my_FileTimeToLocalFileTime);
    iat_override("GetCurrentDirectoryA", my_GetCurrentDirectoryA);
    char sp[MAX_PATH]; snprintf(sp, sizeof sp, "%s\\save", R);
    DWORD a = GetFileAttributesA(sp);
    rh_log("overlay: game=%s disk=%s save=%s\n", G, R, a != INVALID_FILE_ATTRIBUTES ? "staged" : "none (whited-out: no saves)");
}

/* ---- savestates: the overlay (<run>\disk) is state — saves, P2.CFG. A capture is every file under it (read only
 * when the generation moved since the last capture: blobs are shared, refcounted); a restore makes the directory
 * hold exactly the captured files again, and puts back the whiteouts / virtual write times. ---- */
typedef struct { char rel[160]; uint32_t n; uint8_t *bytes; } ffile_t;
typedef struct { uint32_t gen; int ref, nf; ffile_t *f; } fblob_t;
typedef struct { fblob_t *b; char white[64][96]; int nwhite; struct { char rel[96]; uint32_t vms; } wt[256]; int nwt; } fsnap_t;
static fblob_t *g_fcur;
static void walk(const char *dir, const char *rel, fblob_t *b, int *cap)
{
    char pat[MAX_PATH]; snprintf(pat, sizeof pat, "%s\\*", dir);
    WIN32_FIND_DATAA d; HANDLE h = FindFirstFileA(pat, &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!strcmp(d.cFileName, ".") || !strcmp(d.cFileName, "..")) continue;
        char p[MAX_PATH], r[MAX_PATH];
        snprintf(p, sizeof p, "%s\\%s", dir, d.cFileName);
        snprintf(r, sizeof r, "%s%s%s", rel, rel[0] ? "\\" : "", d.cFileName);
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { walk(p, r, b, cap); continue; }
        if (b->nf == *cap) { *cap = *cap ? *cap * 2 : 16; b->f = realloc(b->f, *cap * sizeof *b->f); }
        ffile_t *f = &b->f[b->nf++]; memset(f, 0, sizeof *f);
        snprintf(f->rel, sizeof f->rel, "%s", r);
        HANDLE fh = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (fh != INVALID_HANDLE_VALUE) {
            f->n = GetFileSize(fh, NULL); f->bytes = malloc(f->n ? f->n : 1);
            DWORD got = 0; if (!ReadFile(fh, f->bytes, f->n, &got, NULL) || got != f->n) f->n = got;
            CloseHandle(fh);
        }
    } while (FindNextFileA(h, &d));
    FindClose(h);
}
static void blob_unref(fblob_t *b)
{
    if (!b || --b->ref) return;
    for (int i = 0; i < b->nf; i++) free(b->f[i].bytes);
    free(b->f); free(b);
}
void *rh_files_snap(void)
{
    if (!g_fcur || g_fcur->gen != g_gen) {
        blob_unref(g_fcur);
        g_fcur = calloc(1, sizeof *g_fcur); g_fcur->gen = g_gen; g_fcur->ref = 1;
        int cap = 0; walk(R, "", g_fcur, &cap);
    }
    fsnap_t *s = malloc(sizeof *s);
    s->b = g_fcur; g_fcur->ref++;
    memcpy(s->white, g_white, sizeof g_white); s->nwhite = g_nwhite;
    memcpy(s->wt, g_wt, sizeof g_wt); s->nwt = g_nwt;
    return s;
}
static void rm_extra(const char *dir, const char *rel, const fblob_t *b)
{
    char pat[MAX_PATH]; snprintf(pat, sizeof pat, "%s\\*", dir);
    WIN32_FIND_DATAA d; HANDLE h = FindFirstFileA(pat, &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!strcmp(d.cFileName, ".") || !strcmp(d.cFileName, "..")) continue;
        char p[MAX_PATH], r[MAX_PATH];
        snprintf(p, sizeof p, "%s\\%s", dir, d.cFileName);
        snprintf(r, sizeof r, "%s%s%s", rel, rel[0] ? "\\" : "", d.cFileName);
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { rm_extra(p, r, b); continue; }
        int keep = 0; for (int i = 0; i < b->nf && !keep; i++) keep = !_stricmp(b->f[i].rel, r);
        if (!keep) DeleteFileA(p);
    } while (FindNextFileA(h, &d));
    FindClose(h);
}
void rh_files_unsnap(void *p)
{
    const fsnap_t *s = p;
    memcpy(g_white, s->white, sizeof g_white); g_nwhite = s->nwhite;
    memcpy(g_wt, s->wt, sizeof g_wt); g_nwt = s->nwt;
    if (s->b == g_fcur && g_fcur->gen == g_gen) return;          /* nothing changed on disk since */
    rm_extra(R, "", s->b);
    for (int i = 0; i < s->b->nf; i++) {
        const ffile_t *f = &s->b->f[i];
        char q[MAX_PATH]; snprintf(q, sizeof q, "%s\\%s", R, f->rel);
        mkparents(q);
        HANDLE h = CreateFileA(q, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        DWORD put = 0;
        if (h == INVALID_HANDLE_VALUE || !WriteFile(h, f->bytes, f->n, &put, NULL) || put != f->n)
            rh_log("rh_files: could not put %s back for a savestate (err %lu)\n", f->rel, GetLastError());
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    }
    blob_unref(g_fcur);
    g_fcur = s->b; g_fcur->ref++;
    g_gen = g_fcur->gen;
}
void rh_files_snap_free(void *p)
{
    fsnap_t *s = p; if (!s) return;
    blob_unref(s->b);
    free(s);
}
