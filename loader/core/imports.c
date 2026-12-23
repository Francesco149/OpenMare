/* imports.c: finding and changing entries of a module's import table. */
#include "om.h"

typedef int (*visit)(void **slot, const char *dll, const char *name, void *ctx);        /* 1 = stop */

static void walk(HMODULE m, visit f, void *ctx)
{
    uint8_t *b = (uint8_t *)m;
    IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.Size) return;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(b + dir.VirtualAddress); d->Name; d++) {
        IMAGE_THUNK_DATA32 *n = (void *)(b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk)), *a = (void *)(b + d->FirstThunk);
        for (; n->u1.AddressOfData; n++, a++) {
            const char *name = n->u1.Ordinal & IMAGE_ORDINAL_FLAG32 ? MAKEINTRESOURCEA(n->u1.Ordinal & 0xffff) : (const char *)((IMAGE_IMPORT_BY_NAME *)(b + n->u1.AddressOfData))->Name;
            if (f((void **)&a->u1.Function, (const char *)(b + d->Name), name, ctx)) return;
        }
    }
}

static void store(void **slot, void *v)
{
    DWORD old;
    VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old);
    *slot = v;
    VirtualProtect(slot, sizeof *slot, old, &old);
}

typedef struct { const char *dll, *name; void **slot; } find;
static int is_it(void **slot, const char *dll, const char *name, void *ctx)
{
    find *f = ctx;
    if (lstrcmpiA(dll, f->dll) || !HIWORD(name) != !HIWORD(f->name) || (HIWORD(name) ? lstrcmpA(name, f->name) : name != f->name)) return 0;
    f->slot = slot;
    return 1;
}
void **om_import(HMODULE m, const char *dll, const char *name)
{
    find f = { dll, name, NULL };
    walk(m, is_it, &f);
    return f.slot;
}
void *om_import_set(HMODULE m, const char *dll, const char *name, void *fn)
{
    void **s = om_import(m, dll, name), *old = s ? *s : NULL;
    if (s) store(s, fn);
    return old;
}

typedef struct { uint8_t *lo, *hi; int n; } range;
static int undo(void **slot, const char *dll, const char *name, void *ctx)
{
    range *r = ctx;
    if ((uint8_t *)*slot < r->lo || (uint8_t *)*slot >= r->hi || !lstrcmpiA(dll, "ddraw.dll")) return 0;
    HMODULE m = GetModuleHandleA(dll);
    void *f = m ? (void *)GetProcAddress(m, name) : NULL;
    if (f) { store(slot, f); r->n++; }
    return 0;
}
int om_imports_undo(HMODULE m, HMODULE by)
{
    uint8_t *b = (uint8_t *)by;
    range r = { b, b + ((IMAGE_NT_HEADERS32 *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew))->OptionalHeader.SizeOfImage, 0 };
    walk(m, undo, &r);
    return r.n;
}
