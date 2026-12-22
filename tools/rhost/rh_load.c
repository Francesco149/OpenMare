/* rh_load.c — map retail Patrician 3 (the exe AND its game DLLs) into rhost's own image.
 *
 * Patrician3.exe (ImageBase 0x400000, relocs stripped) statically links MSVC6's CRT and MFC; it
 * imports Archiver.dll, VTO.dll, SchnellTransfer.dll and mss32.dll, and LoadLibrary()s the SGL
 * renderer ddraw_Dll.dll, which imports Archiver.dll + AIM.dll (+ ijl11.dll). Each game DLL links
 * its own static CRT (+ MFC) — i.e. its own heap, TLS slots and globals — and five of them prefer
 * ImageBase 0x10000000, so the system loader scattered them wherever room was left. Here every
 * one of them is hand-mapped at a FIXED slot inside the .bss hole rhost.exe is linked with
 * (rhost.x puts .bss first): MEM_IMAGE pages (SEH handler validation accepts them: rhost.exe has
 * no SafeSEH table), addresses fixed for every run, and every import resolved by rhost — so the
 * override table (heap arena, virtual clock, overlay, handles, windows, input) applies to all
 * retail code alike. ddraw_Dll.dll keeps its preferred 0x05000000 (the port's sgl_* VAs).
 *
 * Not retail: mss32.dll (Miles) is replaced by rh_miles.c. The GOG DirectDraw wrapper
 * (<game>\ddraw.dll, DirectDraw7 + D3D7 on Direct3D 9; AIM.dll and the SGL import it) is
 * hand-mapped too (slot 0x01000000) but as a SYSTEM component: its imports are the real
 * functions except the window / cursor / display / D3D9 / module-lookup ones rh_display.c
 * sandboxes, and its memory is not retail state. Its DllMain runs in Windows' order (before
 * AIM's, after rhost installed its overrides) and patches the user32 imports of "the main
 * module" — GetModuleHandleA(NULL) = the mapped Patrician3.exe — and of ddraw_dll.dll when loaded,
 * exactly as in the owner's game: retail → the wrapper's handler → rhost's override → the OS.
 * Anything else retail asks for (system DLLs, WalType/drvmgt if ever) goes to the system loader. */
#include "rhost.h"

typedef struct { const char *name; uint32_t slot; int wrapper; } slot_t;
static const slot_t SLOTS[] = {
    { "Patrician3.exe",      0x00400000u },
    { "ddraw.dll",           0x01000000u, 1 },   /* the GOG wrapper (prefers 0x18000000) */
    { "ddraw_Dll.dll",       0x05000000u },   /* preferred base: the port's SGL VAs */
    { "Archiver.dll",        0x05100000u },
    { "AIM.dll",             0x05140000u },
    { "VTO.dll",             0x05180000u },
    { "ijl11.dll",           0x051c0000u },
    { "SchnellTransfer.dll", 0x05200000u },
};
#define NSLOTS (int)(sizeof SLOTS / sizeof *SLOTS)

rh_mod_t g_mods[RH_MAX_MODS];
int g_nmods;
static char g_game[MAX_PATH];

static const char *base_name(const char *p) { const char *b = p; for (; *p; p++) if (*p == '\\' || *p == '/') b = p + 1; return b; }
static int name_eq(const char *a, const char *b)
{
    /* "ddraw_dll" == "ddraw_Dll.dll" == "DDRAW_DLL.DLL" */
    char x[64], y[64];
    snprintf(x, sizeof x, "%s", base_name(a)); snprintf(y, sizeof y, "%s", base_name(b));
    if (!strchr(x, '.')) strncat(x, ".dll", sizeof x - strlen(x) - 1);
    if (!strchr(y, '.')) strncat(y, ".dll", sizeof y - strlen(y) - 1);
    return !_stricmp(x, y);
}
static const slot_t *slot_of(const char *name)
{
    for (int i = 0; i < NSLOTS; i++) if (name_eq(SLOTS[i].name, name)) return &SLOTS[i];
    return NULL;
}
rh_mod_t *rh_mod_by_name(const char *n)
{
    for (int i = 0; i < g_nmods; i++) if (name_eq(g_mods[i].name, n)) return &g_mods[i];
    return NULL;
}
rh_mod_t *rh_mod_by_addr(uint32_t a)
{
    for (int i = 0; i < g_nmods; i++) if (a >= g_mods[i].base && a < g_mods[i].base + g_mods[i].size) return &g_mods[i];
    return NULL;
}
int rh_mod_is_retail(HMODULE h) { return rh_mod_by_addr((uint32_t)(uintptr_t)h) != NULL; }

/* ---- the override table: import name → current target (shared by every retail module) ---- */
typedef struct { char name[64]; void *orig, *cur; } imp_t;
#define MAXIMP 2048
static imp_t g_imp[MAXIMP]; static int g_nimp;
static imp_t *imp_find(const char *n)
{
    for (int i = 0; i < g_nimp; i++) if (!strcmp(g_imp[i].name, n)) return &g_imp[i];
    return NULL;
}
static imp_t *imp_add(const char *n, void *orig)
{
    imp_t *e = imp_find(n);
    if (e) return e;
    if (g_nimp == MAXIMP) rh_fatal("rh_load: more than %d distinct imports", MAXIMP);
    e = &g_imp[g_nimp++];
    snprintf(e->name, sizeof e->name, "%s", n);
    e->orig = e->cur = orig;
    return e;
}
static void *sys_proc(const char *n)
{
    static const char *dl[] = { "kernel32.dll", "user32.dll", "gdi32.dll", "advapi32.dll", "winmm.dll", "shell32.dll",
                                "comctl32.dll", "comdlg32.dll", "shlwapi.dll", "ole32.dll", "version.dll", "winspool.drv", NULL };
    for (int i = 0; dl[i]; i++) {
        HMODULE h = GetModuleHandleA(dl[i]);
        if (!h) h = LoadLibraryA(dl[i]);
        void *p = h ? (void *)GetProcAddress(h, n) : NULL;
        if (p) return p;
    }
    return NULL;
}

/* patch every IAT slot named `n` in one retail module / in all of them */
static void patch_mod(rh_mod_t *m, const char *n, void *fn)
{
    if (m->wrapper || m->unloaded) return;
    uint8_t *b = (uint8_t *)(uintptr_t)m->base;
    IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY *idd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!idd->VirtualAddress) return;
    {
        for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(b + idd->VirtualAddress); d->Name; d++) {
            IMAGE_THUNK_DATA32 *ilt = (void *)(b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
            IMAGE_THUNK_DATA32 *iat = (void *)(b + d->FirstThunk);
            for (; ilt->u1.AddressOfData; ilt++, iat++) {
                char key[80];
                if (ilt->u1.Ordinal & IMAGE_ORDINAL_FLAG32)
                    snprintf(key, sizeof key, "%s#%u", (const char *)(b + d->Name), (unsigned)(ilt->u1.Ordinal & 0xffff));
                else
                    snprintf(key, sizeof key, "%s", (const char *)((IMAGE_IMPORT_BY_NAME *)(b + ilt->u1.AddressOfData))->Name);
                if (!strcmp(key, n)) iat->u1.Function = (uint32_t)(uintptr_t)fn;
            }
        }
    }
}
static void patch_all(const char *n, void *fn) { for (int i = 0; i < g_nmods; i++) patch_mod(&g_mods[i], n, fn); }
void iat_override(const char *name, void *fn)
{
    imp_t *e = imp_find(name);
    if (!e) e = imp_add(name, sys_proc(name));
    e->cur = fn;
    patch_all(name, fn);
}
void *iat_lookup(const char *name)
{
    imp_t *e = imp_find(name);
    if (e) return e->cur;
    void *p = sys_proc(name);
    return p ? imp_add(name, p)->cur : NULL;
}
void *iat_original(const char *name) { imp_t *e = imp_find(name); return e ? e->orig : sys_proc(name); }

/* ---- PE mapping ---- */
static uint8_t *read_file(const char *path, long *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n);
    if (fread(b, 1, *n, f) != (size_t)*n) { fclose(f); free(b); return NULL; }
    fclose(f);
    return b;
}
static void unresolved(void) { rh_fatal("call through an UNRESOLVED import (see 'rh_load: unresolved' lines)"); }

void *rh_export(rh_mod_t *m, const char *name)
{
    uint8_t *b = (uint8_t *)(uintptr_t)m->base;
    IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY *ed = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!ed->VirtualAddress) return NULL;
    IMAGE_EXPORT_DIRECTORY *e = (void *)(b + ed->VirtualAddress);
    uint32_t *fns = (void *)(b + e->AddressOfFunctions), *names = (void *)(b + e->AddressOfNames);
    uint16_t *ords = (void *)(b + e->AddressOfNameOrdinals);
    uint32_t idx = 0xffffffffu;
    if ((uintptr_t)name < 0x10000) idx = (uint32_t)(uintptr_t)name - e->Base;
    else for (uint32_t i = 0; i < e->NumberOfNames; i++) if (!strcmp((const char *)(b + names[i]), name)) { idx = ords[i]; break; }
    if (idx >= e->NumberOfFunctions || !fns[idx]) return NULL;
    uint32_t rva = fns[idx];
    if (rva >= ed->VirtualAddress && rva < ed->VirtualAddress + ed->Size) {   /* forwarder "DLL.Name" */
        char fw[128]; snprintf(fw, sizeof fw, "%s", (const char *)(b + rva));
        char *dot = strchr(fw, '.'); if (!dot) return NULL;
        *dot = 0; strncat(fw, ".dll", sizeof fw - strlen(fw) - 1);
        HMODULE h = LoadLibraryA(fw);
        return h ? (void *)GetProcAddress(h, dot + 1) : NULL;
    }
    return (void *)(uintptr_t)rh_port_export((uint32_t)(uintptr_t)(b + rva));
}

static rh_mod_t *map_module(const char *name, uint32_t slot);

HMODULE rh_wrapper(void)
{
    rh_mod_t *m = rh_mod_by_name("ddraw.dll");
    return m ? (HMODULE)(uintptr_t)m->base : NULL;
}

static void *resolve_one(const char *dll, const char *name /* or ordinal */, const char *key, int for_wrapper)
{
    imp_t *e = for_wrapper ? NULL : imp_find(key);
    if (e && e->cur != e->orig) return e->cur;      /* an override already installed */
    void *p = NULL;
    if (O.own_ddraw && !for_wrapper && name_eq(dll, "ddraw.dll")) {   /* rh_ddraw.c in place of GOG's wrapper: never mapped */
        p = rh_ddraw_export(name);
        return p ? imp_add(key, p)->cur : NULL;                          /* external code: thunked onto the system stack */
    }
    const slot_t *s = slot_of(dll);
    if (s) {
        rh_mod_t *m = rh_mod_by_name(dll);
        if (!m || m->unloaded) m = map_module(s->name, s->slot);
        m->pinned = 1;   /* a static import: Windows never unloads it while the importer lives */
        p = rh_export(m, name);
    } else if (name_eq(dll, "mss32.dll")) {
        p = rh_miles_export((uintptr_t)name < 0x10000 ? NULL : name);
    } else {
        HMODULE h = LoadLibraryA(dll);
        p = h ? (void *)GetProcAddress(h, name) : NULL;
    }
    if (!p) return NULL;
    if (for_wrapper) return s ? p : rh_display_wrapper_import(key, p);
    if (!s) return imp_add(key, p)->cur;   /* system imports go through the override table */
    return p;
}

static void resolve_imports(rh_mod_t *m)
{
    uint8_t *b = (uint8_t *)(uintptr_t)m->base;
    IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY *idd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!idd->VirtualAddress) return;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(b + idd->VirtualAddress); d->Name; d++) {
        const char *dll = (const char *)(b + d->Name);
        IMAGE_THUNK_DATA32 *ilt = (void *)(b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA32 *iat = (void *)(b + d->FirstThunk);
        for (; ilt->u1.AddressOfData; ilt++, iat++) {
            char key[80]; const char *nm;
            if (ilt->u1.Ordinal & IMAGE_ORDINAL_FLAG32) {
                nm = (const char *)(uintptr_t)(ilt->u1.Ordinal & 0xffff);
                snprintf(key, sizeof key, "%s#%u", dll, (unsigned)(uintptr_t)nm);
            } else {
                nm = (const char *)((IMAGE_IMPORT_BY_NAME *)(b + ilt->u1.AddressOfData))->Name;
                snprintf(key, sizeof key, "%s", nm);
            }
            void *p = resolve_one(dll, nm, key, m->wrapper);
            if (p) { iat->u1.Function = (uint32_t)(uintptr_t)p; m->n_resolved++; }
            else {
                iat->u1.Function = (uint32_t)(uintptr_t)unresolved; m->n_unresolved++;
                rh_log("rh_load: unresolved %s!%s (imported by %s)\n", dll, key, m->name);
            }
        }
    }
}

static rh_mod_t *map_module(const char *name, uint32_t slot)
{
    rh_mod_t *reuse = rh_mod_by_name(name);   /* a module FreeLibrary'd to zero: a fresh copy at its slot */
    if (!reuse && g_nmods == RH_MAX_MODS) rh_fatal("rh_load: more than %d retail modules", RH_MAX_MODS);
    char path[MAX_PATH]; snprintf(path, sizeof path, "%s\\%s", g_game, name);
    long n; uint8_t *file = read_file(path, &n);
    if (!file) rh_fatal("rh_load: cannot read %s", path);
    IMAGE_NT_HEADERS32 *nt = (void *)(file + ((IMAGE_DOS_HEADER *)file)->e_lfanew);
    uint32_t ib = nt->OptionalHeader.ImageBase, sz = nt->OptionalHeader.SizeOfImage;
    uint8_t *base = (uint8_t *)(uintptr_t)slot;
    DWORD old;
    if (!VirtualProtect(base, sz, PAGE_EXECUTE_READWRITE, &old))
        rh_fatal("rh_load: %s slot %08x+%x is not inside the host hole (err %lu)", name, slot, sz, GetLastError());
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(base + sz - 1, &mi, sizeof mi) || mi.Type != MEM_IMAGE)
        rh_fatal("rh_load: %s slot end %08x is not MEM_IMAGE (the hole is short)", name, slot + sz);
    memset(base, 0, sz);
    memcpy(base, file, nt->OptionalHeader.SizeOfHeaders);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    rh_mod_t *m = reuse ? reuse : &g_mods[g_nmods++];
    memset(m, 0, sizeof *m);
    m->slot = slot;
    m->wrapper = slot_of(name) && slot_of(name)->wrapper;
    snprintf(m->name, sizeof m->name, "%s", name);
    snprintf(m->path, sizeof m->path, "%s", path);
    m->base = slot; m->size = sz;
    m->is_exe = !(nt->FileHeader.Characteristics & IMAGE_FILE_DLL);
    m->entry = nt->OptionalHeader.AddressOfEntryPoint ? slot + nt->OptionalHeader.AddressOfEntryPoint : 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        uint32_t raw = sec[i].SizeOfRawData, vs = sec[i].Misc.VirtualSize ? sec[i].Misc.VirtualSize : raw;
        if (raw > vs) raw = vs;
        if (raw) memcpy(base + sec[i].VirtualAddress, file + sec[i].PointerToRawData, raw);
        uint32_t lo = slot + sec[i].VirtualAddress, hi = (lo + vs + 3u) & ~3u;
        if ((sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) && !m->text_lo) { m->text_lo = lo; m->text_hi = hi; }
        if ((sec[i].Characteristics & IMAGE_SCN_MEM_WRITE) && m->ndata < 4) {
            m->data[m->ndata][0] = lo; m->data[m->ndata][1] = hi; m->ndata++;
        }
    }
    if (slot != ib) {   /* relocate (HIGHLOW only: MSVC6 x86) */
        IMAGE_DATA_DIRECTORY rd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
        if (!rd.VirtualAddress) rh_fatal("rh_load: %s needs relocation to %08x but has no .reloc", name, slot);
        uint32_t delta = slot - ib;
        for (uint32_t at = 0; at + 8 <= rd.Size; ) {
            IMAGE_BASE_RELOCATION *br = (void *)(base + rd.VirtualAddress + at);
            if (br->SizeOfBlock < 8) break;
            uint16_t *e = (uint16_t *)(br + 1);
            for (uint32_t i = 0; i < (br->SizeOfBlock - 8) / 2; i++) {
                uint32_t t = e[i] >> 12;
                if (t == IMAGE_REL_BASED_ABSOLUTE) continue;
                if (t != IMAGE_REL_BASED_HIGHLOW) rh_fatal("rh_load: %s reloc type %u", name, t);
                *(uint32_t *)(base + br->VirtualAddress + (e[i] & 0xfffu)) += delta;
            }
            at += br->SizeOfBlock;
        }
        ((IMAGE_NT_HEADERS32 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.ImageBase = slot;
    }
    free(file);
    resolve_imports(m);
    /* overrides installed before this module mapped (a runtime LoadLibrary) apply to it too — to it ONLY:
     * the wrapper's patches of the exe's imports must survive */
    for (int i = 0; i < g_nimp; i++) if (g_imp[i].cur != g_imp[i].orig) patch_mod(m, g_imp[i].name, g_imp[i].cur);
    if (g_frame || rh_scrub_thunks()) rh_scrub_iat();   /* a runtime map (the SGL): its external calls on the system stack from its DllMain on */
    if (O.coverage) rh_cov_on_map(m->text_lo, m->text_hi);
    rh_uninit_on_map(m);   /* a module mapped at run time (the SGL's re-map): its CRT's small blocks too */
    rh_port_on_map(m);     /* --port: its rows (the SGL is mapped twice) */
    rh_sa_on_map(m);       /* --standalone-all */
    rh_live_on_map(m);     /* --live: the SGL's text-draw call sites */
    rh_log("rh_load: %s at %08x+%x (%s%s) imports %d resolved, %d unresolved\n", name, slot, sz,
           slot == ib ? "preferred base" : "relocated", m->is_exe ? ", exe" : "", m->n_resolved, m->n_unresolved);
    return m;
}

/* DLL_PROCESS_ATTACH, dependencies first (import order), once each */
static void attach(rh_mod_t *m)
{
    if (m->attached || m->is_exe) return;
    m->attached = 1;
    uint8_t *b = (uint8_t *)(uintptr_t)m->base;
    IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY *idd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (idd->VirtualAddress)
        for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(b + idd->VirtualAddress); d->Name; d++) {
            rh_mod_t *dep = rh_mod_by_name((const char *)(b + d->Name));
            if (dep) attach(dep);
        }
    if (m->entry) {
        /* the wrapper is external code: its DllMain runs on the system stack like every other external call */
        void *ep = m->wrapper ? rh_scrub_forward((void *)(uintptr_t)m->entry) : (void *)(uintptr_t)m->entry;
        BOOL ok = ((BOOL (WINAPI *)(HINSTANCE, DWORD, LPVOID))ep)((HINSTANCE)(uintptr_t)m->base, DLL_PROCESS_ATTACH, NULL);
        rh_log("rh_load: %s DllMain(PROCESS_ATTACH) = %d (frame %u)\n", m->name, ok, g_frame);
        if (!ok) rh_fatal("rh_load: %s refused to attach", m->name);
    }
}
void rh_attach_all(void) { for (int i = 0; i < g_nmods; i++) attach(&g_mods[i]); }

/* ---- retail's module APIs ---- */
static HMODULE load_game(const char *n)
{
    const slot_t *s = slot_of(n);
    if (!s) return NULL;
    rh_mod_t *m = rh_mod_by_name(s->name);
    if (!m || m->unloaded) m = map_module(s->name, s->slot);
    attach(m);
    m->refs++;
    return (HMODULE)(uintptr_t)m->base;
}
/* FreeLibrary to zero on a module nothing imports statically: DLL_PROCESS_DETACH, and the next
 * LoadLibrary maps a FRESH copy at the same slot — as Windows does (the exe probes the SGL in
 * 0x4bc010, sgl_ShotDown + FreeLibrary, then loads it again in sgl_boot_hardware 0x4bc680) */
static void unload(rh_mod_t *m)
{
    if (m->entry && m->attached) {
        BOOL ok = ((BOOL (WINAPI *)(HINSTANCE, DWORD, LPVOID))(uintptr_t)m->entry)((HINSTANCE)(uintptr_t)m->base, DLL_PROCESS_DETACH, NULL);
        rh_log("rh_load: %s DllMain(PROCESS_DETACH) = %d (frame %u)\n", m->name, ok, g_frame);
    }
    m->attached = 0; m->unloaded = 1;
}
static HMODULE WINAPI my_LoadLibraryA(LPCSTR n)
{
    if (!n) return LoadLibraryA(n);
    HMODULE h = load_game(n);
    if (h) { rh_log("LoadLibraryA(%s) -> %p (fixed slot, frame %u)\n", n, (void *)h, g_frame); return h; }
    if (name_eq(n, "mss32.dll")) rh_fatal("LoadLibraryA(mss32.dll): retail Miles is replaced (rh_miles.c)");
    h = LoadLibraryA(n);
    rh_log("LoadLibraryA(%s) -> %p (system loader, frame %u)\n", n, (void *)h, g_frame);
    return h;
}
static BOOL WINAPI my_FreeLibrary(HMODULE h)
{
    rh_mod_t *m = rh_mod_by_addr((uint32_t)(uintptr_t)h);
    if (m) {
        if (m->is_exe || m->unloaded) return TRUE;
        if (m->refs > 0) m->refs--;
        if (!m->refs && !m->pinned) unload(m);
        return TRUE;
    }
    return FreeLibrary(h);
}
HMODULE WINAPI rh_GetModuleHandleA(LPCSTR n)
{
    if (!n) return (HMODULE)0x400000;
    rh_mod_t *m = rh_mod_by_name(n);
    if (m && !m->unloaded) return (HMODULE)(uintptr_t)m->base;
    if (m) return NULL;
    return GetModuleHandleA(n);
}
DWORD WINAPI rh_GetModuleFileNameA(HMODULE h, LPSTR buf, DWORD n)
{
    rh_mod_t *m = h ? rh_mod_by_addr((uint32_t)(uintptr_t)h) : &g_mods[0];
    if (m) { snprintf(buf, n, "%s", m->path); return (DWORD)strlen(buf); }
    return GetModuleFileNameA(h, buf, n);
}
static FARPROC WINAPI my_GetProcAddress(HMODULE h, LPCSTR name)
{
    rh_mod_t *m = rh_mod_by_addr((uint32_t)(uintptr_t)h);
    void *p;
    if (m) p = rh_export(m, name);
    else {
        p = (void *)GetProcAddress(h, name);
        if (p && (uintptr_t)name >= 0x10000) {   /* a system function retail resolves by hand: same overrides */
            imp_t *e = imp_find(name);
            if (e && e->cur != e->orig && e->orig == p) p = e->cur;
        }
    }
    if (O.log_load && (uintptr_t)name >= 0x10000) rh_log("GetProcAddress(%p, %s) = %p\n", (void *)h, name, p);
    return (FARPROC)p;
}
/* resources of "the exe" (hModule NULL) live in the hand-mapped image */
#define RMOD(h) ((h) ? (h) : (HMODULE)0x400000)
static HRSRC WINAPI my_FindResourceA(HMODULE h, LPCSTR n, LPCSTR t) { return FindResourceA(RMOD(h), n, t); }
static HGLOBAL WINAPI my_LoadResource(HMODULE h, HRSRC r) { return LoadResource(RMOD(h), r); }
static DWORD WINAPI my_SizeofResource(HMODULE h, HRSRC r) { return SizeofResource(RMOD(h), r); }

/* the wrapper lives in retail's virtual world for these: its handlers (spliced into the exe's imports) call
 * its OWN imports — PeekMessageA (then rescales mouse messages), the cursor, the window geometry — so they
 * must reach rhost's scripted queue / virtual cursor / virtual geometry, not the OS. Bound after rhost
 * installed its overrides (the wrapper is mapped earlier, while resolving the exe's imports). */
void rh_load_rebind_wrapper(void)
{
    static const char *N[] = { "PeekMessageA", "GetMessageA", "GetCursorPos", "SetCursorPos", "ClientToScreen", "ScreenToClient",
                               "GetWindowRect", "GetSystemMetrics", "GetKeyState", "GetAsyncKeyState", NULL };
    rh_mod_t *w = rh_mod_by_name("ddraw.dll");
    if (!w) return;
    uint8_t *b = (uint8_t *)(uintptr_t)w->base;
    IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY *idd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    int n = 0;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(b + idd->VirtualAddress); d->Name; d++) {
        IMAGE_THUNK_DATA32 *ilt = (void *)(b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA32 *iat = (void *)(b + d->FirstThunk);
        for (; ilt->u1.AddressOfData; ilt++, iat++) {
            if (ilt->u1.Ordinal & IMAGE_ORDINAL_FLAG32) continue;
            const char *nm = (const char *)((IMAGE_IMPORT_BY_NAME *)(b + ilt->u1.AddressOfData))->Name;
            for (int k = 0; N[k]; k++) if (!strcmp(nm, N[k])) { iat->u1.Function = (uint32_t)(uintptr_t)iat_lookup(nm); n++; }
        }
    }
    rh_log("wrapper: %d imports bound to retail's virtual world (scripted queue, cursor, geometry)\n", n);
}

int rh_load_retail(const char *gamedir)
{
    GetFullPathNameA(gamedir, sizeof g_game, g_game, NULL);
    for (size_t l = strlen(g_game); l && g_game[l - 1] == '\\'; ) g_game[--l] = 0;
    map_module(SLOTS[0].name, SLOTS[0].slot);     /* the exe; its imports map Archiver / VTO / SchnellTransfer */
    iat_override("LoadLibraryA", my_LoadLibraryA);
    iat_override("FreeLibrary", my_FreeLibrary);
    iat_override("GetModuleHandleA", rh_GetModuleHandleA);
    iat_override("GetModuleFileNameA", rh_GetModuleFileNameA);
    iat_override("GetProcAddress", my_GetProcAddress);
    iat_override("FindResourceA", my_FindResourceA);
    iat_override("LoadResource", my_LoadResource);
    iat_override("SizeofResource", my_SizeofResource);
    int bad = 0;
    for (int i = 0; i < g_nmods; i++) bad += g_mods[i].n_unresolved;
    return bad;
}
