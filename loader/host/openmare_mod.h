/* openmare_mod.h: all that a native mod needs.  Copy it beside your source; MIT licence, as the loader.
 *
 * A native mod is openmare\mods\NAME\ with a mod.toml and NAME.dll (32 bit), which exports
 *     __declspec(dllexport) int OpenMareModInit(const OmApi *api, OmMod *self);      0 = started
 * It is called where init.lua would be: on the game's thread, before the first frame.  `self` stands for the mod in every call.
 * Nothing catches the errors of a native mod: they are the game's crashes.  Everything but `log` and `main` belongs to the game's thread.
 * Fields are only ever added, at the end: check api->size before using one that is newer than ABI 1. */
#ifndef OPENMARE_MOD_H
#define OPENMARE_MOD_H
#include <stdint.h>
#include <stddef.h>

#define OM_ABI 1

typedef struct OmMod OmMod;
typedef struct { uint32_t ecx, edx, eax, esp, ret, va; } OmEntry;                       /* at a function's start: [esp] = ret, arguments from esp + 4 */
typedef struct { uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax; } OmRegs;             /* at a call: arguments from esp; all but esp may be changed */
typedef void (__cdecl *OmFn)(void *user);
typedef void (__cdecl *OmEntryFn)(const OmEntry *at, void *user);
typedef int  (__cdecl *OmSiteFn)(OmRegs *regs, void *user);                             /* before: 1 = do not call; after: the result does not matter */

typedef struct OmApi {
    uint32_t abi, size;                                 /* OM_ABI, sizeof(OmApi) of the loader */
    const char *loader_version, *api_version, *edition; /* "gog", "steam" */

    void (__cdecl *log)(OmMod *self, const char *text); /* any thread */
    const char *(__cdecl *dir)(OmMod *self);            /* the mod's folder, with a \ at the end */
    const char *(__cdecl *data_dir)(OmMod *self);       /* where it may write; made by this call */

    int  (__cdecl *mem_readable)(const void *p, size_t n);
    int  (__cdecl *mem_writable)(const void *p, size_t n);
    int  (__cdecl *mem_read)(const void *from, void *to, size_t n);     /* these never crash: 0 = bad address */
    int  (__cdecl *mem_write)(void *to, const void *from, size_t n);
    int  (__cdecl *mem_patch)(void *to, const void *from, size_t n);    /* also into code */
    uint32_t (__cdecl *mem_scan)(const char *pattern);  /* "8b 0d ?? ?? 40 00" in the game's program; 0 = not there */

    void (__cdecl *main)(OmMod *self, OmFn fn, void *user);             /* once, before the next frame; any thread */
    void (__cdecl *on_frame)(OmMod *self, OmFn fn, void *user);         /* before every frame */
    uint32_t (__cdecl *frame)(void);

    int  (__cdecl *hook_entry)(OmMod *self, uint32_t va, OmEntryFn fn, void *user);     /* sees the start of a function; a handle, 0 = failed */
    int  (__cdecl *hook)(OmMod *self, uint32_t va, void *fn, void **orig);              /* `fn` instead of a function; may run on any thread and cannot be removed */
    int  (__cdecl *hook_callsite)(OmMod *self, uint32_t site, OmSiteFn before, OmSiteFn after, void *user);     /* one call instruction */
    void (__cdecl *hook_remove)(int handle);
    int  (__cdecl *calls_to)(uint32_t va, uint32_t *sites, int max);    /* how many there are */

    const char *(__cdecl *config_get)(OmMod *self, const char *key);    /* as text, the default of mod.toml included; NULL = no such setting */
    void (__cdecl *config_set)(OmMod *self, const char *key, const char *value);

    uint32_t (__cdecl *sym_fn)(const char *name);       /* names of kb/names.tsv; 0 = unknown */
    uint32_t (__cdecl *sym_var)(const char *name);
    const char *(__cdecl *sym_at)(uint32_t va, uint32_t *offset);       /* the name at or before an address */
} OmApi;

typedef int (__cdecl *OmModInit)(const OmApi *api, OmMod *self);
#endif
