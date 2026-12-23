/* map.c — retail's modules without their code: headers and data sections from the user's files at the port's addresses, code sections = INT3 +
 * a jump to the port at each entry; imports; the module functions the game calls (LoadLibrary, GetProcAddress ..).
 *
 * Protection: a code section of retail is read + execute and holds nothing but INT3 and jumps; everything else can not execute.  Two kinds
 * of data lie inside retail's code sections and are kept away from the jumps:
 *   - the index tables of two-level switches in Patrician3.exe's .text: the port names them by symbol (text_XXXXXX), here buffers of our own
 *     that are filled from the file (product_gen.c);
 *   - the ASSEG sections of the SGL and AIM (hand-written blitters between their own variables): plain memory, INT3 at first, not executable;
 *     port code calls the blitters' ports directly (the linker binds those names, build.py), so no jump is needed there.
 *
 * Third-party DLLs are loaded by the system from the game's folder (Miles, Intel's JPEG) or, for GOG's DirectDraw wrapper, loaded by the
 * system and connected here: its DllMain looks up "the main module" and patches that one's window and cursor imports, and the main module
 * must be the mapped Patrician3.exe, not this program. */
#include "product.h"
#include "editions.h"
#include "product_gen.h"

mod_t g_mods[] = {
    { "Patrician3.exe",      0x00400000u, SHA_PATRICIAN3 },
    { "ddraw_Dll.dll",       0x05000000u, SHA_SGL },
    { "Archiver.dll",        0x05100000u, SHA_ARCHIVER },
    { "AIM.dll",             0x05140000u, SHA_AIM },
    { "VTO.dll",             0x05180000u, SHA_VTO },
    { "SchnellTransfer.dll", 0x05200000u, SHA_SCHNELL },
};
const int g_nmods = sizeof g_mods / sizeof *g_mods;
#define EXE (&g_mods[0])
#define PTR(va) ((uint8_t *)(uintptr_t)(va))
#define U32(p) ((uint32_t)(uintptr_t)(p))

/* .bss comes first in this program (rhost.x), so this hole covers 0x400000..0x5400000: the loader keeps the place free for us */
__attribute__((aligned(4096))) char g_retail_hole[0x5200000];

static int same_dll(const char *a, const char *b)
{
    const char *x = strrchr(a, '\\'); x = x ? x + 1 : a;
    size_t n = strlen(b), k = strlen(x);
    return !_stricmp(x, b) || (!strchr(x, '.') && k + 4 == n && !_strnicmp(x, b, k) && !_stricmp(b + k, ".dll"));
}
static mod_t *mod_by_name(const char *n) { for (int i = 0; i < g_nmods; i++) if (same_dll(n, g_mods[i].file)) return &g_mods[i]; return NULL; }
mod_t *mod_by_addr(uint32_t a) { for (int i = 0; i < g_nmods; i++) if (g_mods[i].size && a - g_mods[i].base < g_mods[i].size) return &g_mods[i]; return NULL; }
int in_code(uint32_t va)
{
    const mod_t *m = mod_by_addr(va);
    for (int i = 0; m && i < m->nsec; i++) if (m->sec[i].code && va - m->sec[i].lo < m->sec[i].size) return 1;
    return 0;
}
int row_first(uint32_t va)
{
    int lo = 0, hi = g_nrows;
    while (lo < hi) { int k = (lo + hi) / 2; if (g_rows[k].va < va) lo = k + 1; else hi = k; }
    return lo;
}
const row_t *row_below(uint32_t va) { int i = row_first(va + 1); return i ? &g_rows[i - 1] : NULL; }

/* ---- the files ---- */
static void game_path(char *out, const char *file) { snprintf(out, MAX_PATH, "%s\\%s", g_game, file); }
static FILE *open_mod(const mod_t *m)
{
    char p[MAX_PATH]; game_path(p, m->file);
    FILE *f = fopen(p, "rb");
    if (!f) stop("%s is missing.\n\nThe folder\n%s\nis not a complete installation of Patrician III.", m->file, g_game);
    return f;
}
static void read_at(FILE *f, const mod_t *m, uint32_t off, void *to, uint32_t n)
{
    if (n && (fseek(f, (long)off, SEEK_SET) || fread(to, 1, n, f) != n)) stop("%s cannot be read to its end. Is the installation damaged?", m->file);
}
static void sha256_hex(FILE *f, char out[65])
{
    HCRYPTPROV p = 0; HCRYPTHASH h = 0; DWORD n = 32; BYTE b[1 << 14], d[32];
    out[0] = 0;
    if (!CryptAcquireContextA(&p, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return;
    if (CryptCreateHash(p, CALG_SHA_256, 0, 0, &h)) {
        size_t k;
        while ((k = fread(b, 1, sizeof b, f)) > 0) CryptHashData(h, b, (DWORD)k, 0);
        if (CryptGetHashParam(h, HP_HASHVAL, d, &n, 0)) for (int i = 0; i < 32; i++) snprintf(out + 2 * i, 3, "%02x", d[i]);
        CryptDestroyHash(h);
    }
    CryptReleaseContext(p, 0);
}
/* every address the port uses is one of this edition */
void map_check_files(void)
{
    char bad[512] = "";
    for (int i = 0; i < g_nmods; i++) {
        char hex[65];
        FILE *f = open_mod(&g_mods[i]);
        sha256_hex(f, hex);
        fclose(f);
        say("file %s sha256 %s%s\n", g_mods[i].file, hex[0] ? hex : "(no hash service)", hex[0] && strcmp(hex, g_mods[i].sha256) ? " UNKNOWN" : "");
        if (strcmp(hex, g_mods[i].sha256)) { strcat(bad, "    "); strcat(bad, g_mods[i].file); strcat(bad, "\n"); }
    }
    if (bad[0]) stop("These files are not the ones this program knows:\n%s\nIt works with the English edition of Patrician III that GOG sells, unmodified.\n\nFolder: %s", bad, g_game);
}

/* ---- imports ---- */
static HMODULE WINAPI my_GetModuleHandleA(LPCSTR n)
{
    if (!n) return (HMODULE)PTR(EXE->base);
    mod_t *m = mod_by_name(n);
    return !m ? GetModuleHandleA(n) : m->mapped ? (HMODULE)PTR(m->base) : NULL;
}
static DWORD WINAPI my_GetModuleFileNameA(HMODULE h, LPSTR b, DWORD n)
{
    mod_t *m = h ? mod_by_addr(U32(h)) : EXE;
    if (!m) return GetModuleFileNameA(h, b, n);
    char p[MAX_PATH]; game_path(p, m->file);
    snprintf(b, n, "%s", p);
    return (DWORD)strlen(b);
}
static HMODULE WINAPI my_GetModuleHandleW(LPCWSTR n)
{
    char a[MAX_PATH];
    if (!n) return my_GetModuleHandleA(NULL);
    if (!WideCharToMultiByte(CP_ACP, 0, n, -1, a, sizeof a, NULL, NULL)) return NULL;
    return mod_by_name(a) ? my_GetModuleHandleA(a) : GetModuleHandleW(n);
}
static DWORD WINAPI my_GetModuleFileNameW(HMODULE h, LPWSTR b, DWORD n)
{
    char a[MAX_PATH];
    if (h && !mod_by_addr(U32(h))) return GetModuleFileNameW(h, b, n);
    my_GetModuleFileNameA(h, a, sizeof a);
    int k = MultiByteToWideChar(CP_ACP, 0, a, -1, b, (int)n);
    return k ? (DWORD)k - 1 : 0;
}
static uint32_t port_of(uint32_t va)                    /* an address handed out: of a function in ASSEG the port's own, there is no jump */
{
    int i = row_first(va);
    const mod_t *m = mod_by_addr(va);
    for (int k = 0; m && k < m->nsec; k++)
        if (m->sec[k].code && m->sec[k].writable && va - m->sec[k].lo < m->sec[k].size && i < g_nrows && g_rows[i].va == va) return U32(g_rows[i].fn);
    return va;
}
static void *export_of(const mod_t *m, const char *name)
{
    const uint8_t *b = PTR(m->base);
    const IMAGE_NT_HEADERS32 *nt = (const void *)(b + ((const IMAGE_DOS_HEADER *)b)->e_lfanew);
    const IMAGE_DATA_DIRECTORY *ed = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!ed->VirtualAddress) return NULL;
    const IMAGE_EXPORT_DIRECTORY *e = (const void *)(b + ed->VirtualAddress);
    const uint32_t *fn = (const void *)(b + e->AddressOfFunctions), *nm = (const void *)(b + e->AddressOfNames);
    const uint16_t *od = (const void *)(b + e->AddressOfNameOrdinals);
    uint32_t k = ~0u;
    if (U32(name) < 0x10000) k = U32(name) - e->Base;
    else for (uint32_t i = 0; i < e->NumberOfNames; i++) if (!strcmp((const char *)(b + nm[i]), name)) { k = od[i]; break; }
    return k < e->NumberOfFunctions && fn[k] ? PTR(port_of(m->base + fn[k])) : NULL;
}
static mod_t *map_mod(mod_t *m);
static void attach(mod_t *m);
static void wrapper_attach(void);

static HMODULE WINAPI my_LoadLibraryA(LPCSTR n)
{
    mod_t *m = n ? mod_by_name(n) : NULL;
    if (m) { map_mod(m); wrapper_attach(); attach(m); m->refs++; say("LoadLibrary %s: mapped at %08x\n", n, m->base); return (HMODULE)PTR(m->base); }
    HMODULE h = LoadLibraryA(n);
    say("LoadLibrary %s: %p\n", n ? n : "(null)", (void *)h);
    return h;
}
/* The game looks at the SGL once, frees it and loads it again: it must get fresh variables, as from Windows. */
static BOOL WINAPI my_FreeLibrary(HMODULE h)
{
    mod_t *m = mod_by_addr(U32(h));
    if (!m) return FreeLibrary(h);
    if (m->refs > 0) m->refs--;
    if (!m->refs && !m->pinned && m->mapped && m != EXE) {
        if (m->entry && m->attached) ((BOOL (WINAPI *)(HINSTANCE, DWORD, LPVOID))PTR(m->entry))((HINSTANCE)PTR(m->base), DLL_PROCESS_DETACH, NULL);
        m->attached = m->mapped = 0;
        say("FreeLibrary %s\n", m->file);
    }
    return TRUE;
}
static FARPROC WINAPI my_GetProcAddress(HMODULE h, LPCSTR n)
{
    mod_t *m = mod_by_addr(U32(h));
    return m ? (FARPROC)export_of(m, n) : GetProcAddress(h, n);
}
#define RES(h) ((h) ? (h) : (HMODULE)PTR(EXE->base))
static HRSRC WINAPI my_FindResourceA(HMODULE h, LPCSTR n, LPCSTR t) { return FindResourceA(RES(h), n, t); }
static HGLOBAL WINAPI my_LoadResource(HMODULE h, HRSRC r) { return LoadResource(RES(h), r); }
static DWORD WINAPI my_SizeofResource(HMODULE h, HRSRC r) { return SizeofResource(RES(h), r); }
/* the game's window gets the icon of this program, not the one in the original's resources */
static HICON WINAPI my_LoadIconA(HINSTANCE h, LPCSTR n)
{
    if (U32(h) != EXE->base) return LoadIconA(h, n);
    return LoadImageA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
}
static LPSTR WINAPI my_GetCommandLineA(void) { return g_cmdline; }
static LPTOP_LEVEL_EXCEPTION_FILTER WINAPI my_SetUnhandledExceptionFilter(LPTOP_LEVEL_EXCEPTION_FILTER f) { (void)f; return NULL; }     /* ours names the place */
static int WINAPI my_MessageBoxA(HWND w, LPCSTR t, LPCSTR c, UINT f)
{
    say("message box [%s] %s\n", c ? c : "", t ? t : "");
    return g_quiet ? IDOK : MessageBoxA(w, t, c, f);
}
static VOID WINAPI my_ExitProcess(UINT code) { say("the game ends (code %u)\n", code); audit_process("at the end"); ExitProcess(code); }
static const struct { const char *name; void *fn; } OURS[] = {
    { "LoadLibraryA", my_LoadLibraryA }, { "FreeLibrary", my_FreeLibrary }, { "GetProcAddress", my_GetProcAddress },
    { "GetModuleHandleA", my_GetModuleHandleA }, { "GetModuleFileNameA", my_GetModuleFileNameA },
    { "FindResourceA", my_FindResourceA }, { "LoadResource", my_LoadResource }, { "SizeofResource", my_SizeofResource },
    { "GetCommandLineA", my_GetCommandLineA }, { "SetUnhandledExceptionFilter", my_SetUnhandledExceptionFilter },
    { "MessageBoxA", my_MessageBoxA }, { "ExitProcess", my_ExitProcess }, { "LoadIconA", my_LoadIconA },
};
static const struct { const char *name; void *fn; } WRAPPERS[] = {      /* what the wrapper asks about "the main module" */
    { "GetModuleHandleA", my_GetModuleHandleA }, { "GetModuleHandleW", my_GetModuleHandleW },
    { "GetModuleFileNameA", my_GetModuleFileNameA }, { "GetModuleFileNameW", my_GetModuleFileNameW },
};

static void __cdecl unresolved(void) { stop("The game called a system function that this computer does not have (see openmare.log)."); }

/* fills the import table of an image; to_wrapper: GOG's DLL, whose imports are the system's */
static HMODULE third_party(const char *dll);
static void link_imports(uint8_t *b, const char *who, int to_wrapper)
{
    const IMAGE_NT_HEADERS32 *nt = (const void *)(b + ((const IMAGE_DOS_HEADER *)b)->e_lfanew);
    uint32_t dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(b + dir); dir && d->Name; d++) {
        const char *dll = (const char *)(b + d->Name);
        IMAGE_THUNK_DATA32 *in = (void *)(b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk)), *out = (void *)(b + d->FirstThunk);
        mod_t *m = to_wrapper ? NULL : mod_by_name(dll);
        HMODULE h = NULL;
        if (m) { map_mod(m); m->pinned = 1; } else h = to_wrapper ? LoadLibraryA(dll) : third_party(dll);
        if (!m && !h) say("import: %s, which %s needs, does not load (error %lu)\n", dll, who, GetLastError());
        for (; in->u1.AddressOfData; in++, out++) {
            int ord = (in->u1.Ordinal & IMAGE_ORDINAL_FLAG32) != 0;
            const char *n = ord ? (const char *)PTR(in->u1.Ordinal & 0xffff) : (const char *)((IMAGE_IMPORT_BY_NAME *)(b + in->u1.AddressOfData))->Name;
            void *p = NULL;
            if (!ord && !m) {
                if (to_wrapper) { p = debugwin_import(n); for (size_t i = 0; i < sizeof WRAPPERS / sizeof *WRAPPERS; i++) if (!strcmp(WRAPPERS[i].name, n)) p = WRAPPERS[i].fn; }
                else for (size_t i = 0; i < sizeof OURS / sizeof *OURS; i++) if (!strcmp(OURS[i].name, n)) p = OURS[i].fn;
            }
            if (!p) p = m ? export_of(m, n) : h ? (void *)GetProcAddress(h, n) : NULL;
            if (!p) { if (ord) say("import: %s needs %s #%u: not there\n", who, dll, (unsigned)U32(n)); else say("import: %s needs %s!%s: not there\n", who, dll, n); p = (void *)unresolved; }
            DWORD old;
            if (to_wrapper) VirtualProtect(&out->u1.Function, 4, PAGE_READWRITE, &old);
            out->u1.Function = U32(p);
            if (to_wrapper) VirtualProtect(&out->u1.Function, 4, old, &old);
        }
    }
}

static uint8_t *g_wrapper;                              /* GOG's ddraw.dll, not attached yet */
static int g_wrapper_attached;
/* did the system load this very file?  Wine prefers its own ddraw.dll and still reports the path that was asked for */
static int is_file(HMODULE h, const char *path)
{
    uint8_t b[1024] = { 0 };
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    const uint8_t *m = (const uint8_t *)h;
    LONG at = ((const IMAGE_DOS_HEADER *)b)->e_lfanew;
    if (n < sizeof b || at != ((const IMAGE_DOS_HEADER *)m)->e_lfanew || at > (LONG)(sizeof b - sizeof(IMAGE_NT_HEADERS32))) return 0;
    const IMAGE_NT_HEADERS32 *x = (const void *)(b + at), *y = (const void *)(m + at);
    return x->FileHeader.TimeDateStamp == y->FileHeader.TimeDateStamp && x->OptionalHeader.SizeOfImage == y->OptionalHeader.SizeOfImage;
}
static HMODULE third_party(const char *dll)
{
    char p[MAX_PATH]; game_path(p, dll);
    if (same_dll(dll, "ddraw.dll")) {
        static HMODULE h;
        if (h) return h;
        if (!g_system_ddraw && GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES && (h = LoadLibraryExA(p, NULL, DONT_RESOLVE_DLL_REFERENCES)) != NULL) {
            if (is_file(h, p)) { say("DirectDraw: %s at %p\n", p, (void *)h); g_wrapper = (uint8_t *)h; return h; }
            FreeLibrary(h);                             /* wine's own: loaded again below, the normal way */
        }
        h = LoadLibraryA("ddraw.dll");
        say("DirectDraw: the system's, at %p\n", (void *)h);
        return h;
    }
    HMODULE h = NULL;
    if (GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES) { h = LoadLibraryExA(p, NULL, LOAD_WITH_ALTERED_SEARCH_PATH); say("third party: %s at %p\n", dll, (void *)h); }
    return h ? h : LoadLibraryA(dll);
}
static void wrapper_attach(void)
{
    if (!g_wrapper || g_wrapper_attached) return;
    g_wrapper_attached = 1;
    link_imports(g_wrapper, "ddraw.dll", 1);
    const IMAGE_NT_HEADERS32 *nt = (const void *)(g_wrapper + ((const IMAGE_DOS_HEADER *)g_wrapper)->e_lfanew);
    BOOL ok = ((BOOL (WINAPI *)(HINSTANCE, DWORD, LPVOID))(g_wrapper + nt->OptionalHeader.AddressOfEntryPoint))((HINSTANCE)g_wrapper, DLL_PROCESS_ATTACH, NULL);
    say("DirectDraw wrapper attached: %d\n", ok);
    if (!ok) stop("GOG's ddraw.dll did not start. Try the option --system-ddraw.");
}

/* ---- the image ---- */
static int is_code(const IMAGE_SECTION_HEADER *s) { return (s->Characteristics & (IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE)) != 0; }

/* a jump to the port at each entry.  An entry with less room than the 5 bytes gets a 2-byte jump to a free spot near it, one of a single byte
 * stays INT3 and is led on by the exception handler (product.c). */
static void put_jump(uint32_t at, uint32_t to) { *PTR(at) = 0xE9; *(uint32_t *)PTR(at + 1) = to - (at + 5); }
static void put_jumps(mod_t *m, const sec_t *s)
{
    int a = row_first(s->lo), e = row_first(s->lo + s->size);
    for (int i = a; i < e; i++) {
        uint32_t next = i + 1 < e ? g_rows[i + 1].va : s->lo + s->size;
        if (next - g_rows[i].va >= 5) { put_jump(g_rows[i].va, U32(g_rows[i].fn)); m->jumps++; }
    }
    for (int i = a; i < e; i++) {
        uint32_t va = g_rows[i].va, next = i + 1 < e ? g_rows[i + 1].va : s->lo + s->size, spot = 0;
        if (next - va >= 5) continue;
        if (next - va >= 2)
            for (uint32_t t = va > s->lo + 126 ? va - 126 : s->lo; t < va + 124 && t + 5 <= s->lo + s->size && !spot; t++) {
                int free = !(t < va + 2 && t + 5 > va);
                for (int k = 0; k < 5; k++) free &= *PTR(t + k) == 0xCC;
                for (int k = row_first(t); k < g_nrows && g_rows[k].va < t + 5; k++) free = 0;
                if (free) spot = t;
            }
        if (!spot) { m->traps++; continue; }
        put_jump(spot, U32(g_rows[i].fn));
        *PTR(va) = 0xEB; *PTR(va + 1) = (uint8_t)(spot - (va + 2));
        m->jumps++;
    }
}
static void protect(const mod_t *m, int open)
{
    DWORD old;
    for (int i = 0; i < m->nsec; i++) {
        const sec_t *s = &m->sec[i];
        DWORD want = s->code && !s->writable ? PAGE_EXECUTE_READ : s->writable || open ? PAGE_READWRITE : PAGE_READONLY;
        if (!VirtualProtect(PTR(s->lo), s->size, want, &old)) stop("The memory of %s cannot be protected (error %lu).", m->file, GetLastError());
    }
}
static mod_t *map_mod(mod_t *m)
{
    if (m->mapped) return m;
    int again = m->size != 0;
    m->mapped = 1;
    FILE *f = open_mod(m);
    uint8_t hdr[4096];
    read_at(f, m, 0, hdr, sizeof hdr);
    const IMAGE_NT_HEADERS32 *nt = (const void *)(hdr + ((const IMAGE_DOS_HEADER *)hdr)->e_lfanew);
    const IMAGE_SECTION_HEADER *sh = IMAGE_FIRST_SECTION(nt);
    uint32_t delta = m->base - nt->OptionalHeader.ImageBase;
    uint8_t *base = PTR(m->base);
    if (!again) {
        m->size = nt->OptionalHeader.SizeOfImage;
        m->entry = nt->OptionalHeader.AddressOfEntryPoint ? m->base + nt->OptionalHeader.AddressOfEntryPoint : 0;
        m->nsec = nt->FileHeader.NumberOfSections;
        for (int i = 0; i < m->nsec; i++) {
            sec_t *s = &m->sec[i];
            uint32_t vs = sh[i].Misc.VirtualSize, raw = sh[i].SizeOfRawData;
            *s = (sec_t){ .lo = m->base + sh[i].VirtualAddress, .size = vs, .code = is_code(&sh[i]), .writable = (sh[i].Characteristics & IMAGE_SCN_MEM_WRITE) != 0,
                          .file_off = sh[i].PointerToRawData, .raw = raw < vs ? raw : vs };
            memcpy(s->name, sh[i].Name, 8);
        }
    } else protect(m, 1);
    memcpy(base, hdr, nt->OptionalHeader.SizeOfHeaders < sizeof hdr ? nt->OptionalHeader.SizeOfHeaders : sizeof hdr);
    for (int i = 0; i < m->nsec; i++) {
        const sec_t *s = &m->sec[i];
        if (s->code) {                                                  /* never read from the file */
            if (again && !s->writable) continue;
            memset(PTR(s->lo), 0xCC, s->size);
            if (!s->writable) put_jumps(m, s); else m->direct = row_first(s->lo + s->size) - row_first(s->lo);
        } else {
            memset(PTR(s->lo), 0, s->size);
            read_at(f, m, s->file_off, PTR(s->lo), s->raw);
        }
    }
    const IMAGE_DATA_DIRECTORY *rd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    for (uint32_t at = 0; delta && at + 8 <= rd->Size; ) {              /* the DLLs' data: pointers in it move with the module */
        const IMAGE_BASE_RELOCATION *br = (const void *)(base + rd->VirtualAddress + at);
        if (br->SizeOfBlock < 8) break;
        const uint16_t *e = (const uint16_t *)(br + 1);
        for (uint32_t i = 0; i < (br->SizeOfBlock - 8) / 2; i++) {
            uint32_t va = m->base + br->VirtualAddress + (e[i] & 0xfff);
            if (e[i] >> 12 == IMAGE_REL_BASED_HIGHLOW && !in_code(va)) *(uint32_t *)PTR(va) += delta;
        }
        at += br->SizeOfBlock;
    }
    ((IMAGE_NT_HEADERS32 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.ImageBase = m->base;
    if (m == EXE) for (int i = 0; g_text_tables[i].size; i++)            /* the switch tables, the only bytes taken from a code section */
        for (int k = 0; k < m->nsec; k++)
            if (g_text_tables[i].va - m->sec[k].lo < m->sec[k].size) read_at(f, m, m->sec[k].file_off + (g_text_tables[i].va - m->sec[k].lo), g_text_tables[i].to, g_text_tables[i].size);
    fclose(f);
    link_imports(base, m->file, 0);
    protect(m, 0);
    say("%s at %08x: %d jumps, %d entries that trap, %d ports bound directly\n", m->file, m->base, m->jumps, m->traps, m->direct);
    if (!again) audit_module(m);
    return m;
}
static void attach(mod_t *m)
{
    if (m->attached || m == EXE) return;
    m->attached = 1;
    uint8_t *b = PTR(m->base);
    uint32_t dir = ((IMAGE_NT_HEADERS32 *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew))->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(b + dir); dir && d->Name; d++) { mod_t *dep = mod_by_name((const char *)(b + d->Name)); if (dep) attach(dep); }
    BOOL ok = !m->entry || ((BOOL (WINAPI *)(HINSTANCE, DWORD, LPVOID))PTR(m->entry))((HINSTANCE)b, DLL_PROCESS_ATTACH, NULL);
    say("%s attached: %d\n", m->file, ok);
    if (!ok) stop("%s did not start.", m->file);
}
void map_all(void) { map_mod(EXE); }
void map_attach_all(void) { wrapper_attach(); for (int i = 0; i < g_nmods; i++) if (g_mods[i].mapped) attach(&g_mods[i]); }
