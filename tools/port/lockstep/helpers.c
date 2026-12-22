/* helpers.c — the functions gcc calls on its own account, for the flat port image lockstep.py links (never part of the product) */
typedef unsigned int u32; typedef unsigned char u8;
void *memcpy(void *d, const void *s, u32 n) { u8 *a = d; const u8 *b = s; while (n >= 4) { *(u32 *)a = *(const u32 *)b; a += 4; b += 4; n -= 4; } while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, u32 n) { u8 *a = d; const u8 *b = s; if (a <= b || a >= b + n) return memcpy(d, s, n); while (n--) a[n] = b[n]; return d; }
void *memset(void *d, int v, u32 n) { u8 *a = d; u32 w = (v & 255) * 0x01010101u; while (n >= 4) { *(u32 *)a = w; a += 4; n -= 4; } while (n--) *a++ = v; return d; }
int memcmp(const void *x, const void *y, u32 n) { const u8 *a = x, *b = y; for (; n--; a++, b++) if (*a != *b) return *a < *b ? -1 : 1; return 0; }
u32 strlen(const char *s) { const char *p = s; while (*p) p++; return p - s; }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) ; return r; }
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (u8)*a - (u8)*b; }
/* pull the 64-bit helpers of libgcc in */
extern long long __divdi3(long long, long long), __moddi3(long long, long long); extern unsigned long long __udivdi3(unsigned long long, unsigned long long), __umoddi3(unsigned long long, unsigned long long);
void *lockstep_keep[] = {__divdi3, __moddi3, __udivdi3, __umoddi3};
__asm__(".globl ___chkstk_ms\n___chkstk_ms:\n ret\n.globl ___chkstk\n___chkstk:\n.globl __alloca\n__alloca:\n popl %ecx\n subl %eax,%esp\n pushl %ecx\n ret\n");

/* tools/port/rt/eh.c: entered by Windows and by `throw;` only, which no run here does */
int eh_frame(void *rec, void *node, unsigned info, void *block, int top) { return 1; }
void eh_again(int top) { __builtin_trap(); }
void eh_lost(void) { __builtin_trap(); }
