/* edition.c: which build of the game this is (docs/findings/editions.md).
 *
 * GOG and Steam sell the same program, linked 2003-09-02.  Steam's file is wrapped (SteamStub 2.1: the code is encrypted until the wrapper has run);
 * GOG has changed ten bytes of code and one of data.  Those eleven go into Steam's copy in memory, so that everything after this works on one build. */
#include "om.h"

const char *om_edition_name = "unknown";
#define CODE      0x401000u
#define CODE_SIZE 0x2682c5u
#define BUILD     0x3f544d3cu
#define GOG_CODE  0x4ea8277334ea5a0eull

static const struct { uint32_t va; uint8_t n, steam[2], gog[2]; } g_change[] = {
    { 0x402e3e, 1, { 0x02 }, { 0x01 } },                /* the display modes that P3Setup found: HKEY_LOCAL_MACHINE, GOG reads HKEY_CURRENT_USER */
    { 0x69299b, 1, { '2' }, { '3' } },                  /* .. in SOFTWARE\Ascaron\Patrizier 2, GOG: 3 */
    { 0x45cf29, 2, { 0xf7, 0xd8 }, { 0x33, 0xc0 } },    /* /norescheck is always on: in the options .. */
    { 0x4634b9, 2, { 0x74, 0x0d }, { 0x90, 0x90 } },    /* .. and at the start */
    { 0x4bcce6, 1, { 0x74 }, { 0xeb } },                /* the window's style is not changed when the screen mode is */
    { 0x4c0b01, 1, { 0x74 }, { 0xeb } },                /* .. nor when the window is made */
    { 0x4bd63c, 2, { 0xeb, 0x04 }, { 0x90, 0x90 } },    /* the mouse pointer is not pushed back at the edge of the picture */
    { 0x4bd640, 1, { 0x74 }, { 0xeb } },
};

static IMAGE_NT_HEADERS32 *header(void)
{
    uint8_t *b = (uint8_t *)GetModuleHandleW(NULL);
    return (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
}
int om_is_the_game(void)
{
    IMAGE_NT_HEADERS32 *h = header();
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(h);
    return h->FileHeader.TimeDateStamp == BUILD && h->OptionalHeader.ImageBase == 0x400000 && s->VirtualAddress == 0x1000 && s->Misc.VirtualSize == CODE_SIZE;
}
static uint64_t code_hash(void)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (const uint8_t *p = (void *)CODE, *e = p + CODE_SIZE; p < e; p++) h = (h ^ *p) * 0x100000001b3ull;
    return h;
}
int om_edition(void)
{
    int steam = 0, gog = 0, n = sizeof g_change / sizeof *g_change;
    for (int i = 0; i < n; i++) {
        const void *p = (void *)(uintptr_t)g_change[i].va;
        steam += !memcmp(p, g_change[i].steam, g_change[i].n);
        gog += !memcmp(p, g_change[i].gog, g_change[i].n);
    }
    if (steam == n) for (int i = 0; i < n; i++) om_patch(g_change[i].va, g_change[i].steam, g_change[i].gog, g_change[i].n);
    uint64_t h = code_hash();
    if (h == GOG_CODE) om_edition_name = steam == n ? "Steam" : "GOG";
    else om_log("the code is not that of a known build: %08lx%08lx, Steam's bytes %d of %d, GOG's %d", (unsigned long)(h >> 32), (unsigned long)h, steam, n, gog);
    return h == GOG_CODE ? OM_KNOWN : OM_UNKNOWN;
}
