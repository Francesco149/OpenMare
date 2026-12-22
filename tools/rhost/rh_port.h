/* rh_port.h — the port's row table (src/p3: functions in retail's own calling convention) */
#pragma once
#include <stdint.h>
enum { PR_VOID, PR_I8, PR_I16, PR_I32, PR_I64, PR_F };      /* what a function returns: nothing, al, ax, eax, edx:eax, st0 */
enum { PM_OFF, PM_SHADOW, PM_REPLACE };
typedef struct {
    uint32_t va;
    void (*fn)(void);
    const char *name;
    uint16_t args;                   /* bytes of stack arguments (stdcall / thiscall: what `retn` pops) */
    uint8_t kind, is_cdecl, is_test;
    uint8_t mode;
    uint8_t dev;                     /* shadow: it touches the fake device (seen in a compare): device memory is mirrored for it */
    uint8_t keep;                    /* registers retail leaves alone and its callers count on (keeps.txt): 1 ecx, 2 edx */
    uint8_t refused;                 /* asked for, not installed (the log says why) */
    void *run;                       /* what stands in for retail: the port, or for a `keep` row the stub around it */
    long calls;                      /* the row's stub counts every call (both modes) */
    /* shadow (rh_shx.c) */
    long countdown, gap;             /* calls until the next compare; the present gap */
    long compared, diverged, skipped, faults;
    uint32_t first_frame;
    const char *skip_why;            /* the last reason a compare was given up */
    char *first;                     /* the first divergence */
    uint32_t us;                     /* time spent comparing, microseconds */
    uint32_t pages;                  /* pages written, summed over the compares */
    uint32_t ret_only, ret_bytes;    /* divergences in the return value alone; the bytes of eax that differed in one (a mask) */
} prow_t;
extern prow_t *g_prow;
extern int g_nprow;
extern uint32_t g_shx_first, g_shx_cap;                     /* shadow sampling: FIRST calls each, then doubling gaps, CAP in all */
prow_t *rh_port_row_of(uint32_t va);                         /* the active row at a VA, or NULL */
uint32_t rh_port_unthunk(uint32_t v);                       /* a shadow thunk's address → its function's VA (else v) */
int  rh_port_in_code(uint32_t eip);                          /* inside rhost.exe's .text */
const char *rh_func_name(uint32_t va, uint32_t *start);      /* the function containing va (<rundir>\funcs.txt), or "?" */
int  rh_port_owned(int i, uint32_t *lo, uint32_t *hi);       /* the ranges rhost took over itself */
int  rh_func_count(void);
int  rh_func_at(int i, uint32_t *va, uint32_t *size, const char **name);
