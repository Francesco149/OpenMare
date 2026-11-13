/* rh_input.c — retail's input: scripted window messages + a virtual cursor / keyboard.
 *
 * Patrician 3 has no DirectInput: mouse and keyboard reach the game as window messages through
 * its pump (0x4b8a40: PeekMessageA(PM_REMOVE) + DispatchMessageA every frame; MFC's own pump
 * around it), plus GetKeyState / GetKeyboardState / ToAscii polls and SetCursorPos clamping
 * (0x4bd340). Here retail's PeekMessageA / GetMessageA serve a FAKE queue first: the trace's
 * messages for the current frame (frame = presents completed), posted to the game window. The
 * real queue only contributes what retail itself posted (WM_QUIT, MFC's private messages, ...):
 * OS input, paint, timer and broadcast messages are dropped there (rh_display.c filters the
 * same set at the window procedure). MSG.time / MSG.pt, GetMessageTime / GetMessagePos,
 * GetCursorPos, GetKeyState, GetAsyncKeyState, GetKeyboardState are the virtual clock / cursor
 * / key state; SetCursorPos moves only the virtual cursor; ToAscii uses a fixed US layout;
 * TranslateMessage is a no-op (a trace carries its WM_CHARs).
 *
 * Trace (.jsonl; '#' lines are comments; {"meta"...} / {"savefile"...} lines are for rhost.py):
 *   {"frame":N,"m":[[MSG,WPARAM,LPARAM],...]}   raw messages to the game window, in order
 *   {"frame":N,"move":[x,y]}  "ldown" / "lup" / "rdown" / "rup":[x,y]   mouse (client coords)
 *   {"frame":N,"keydown":VK} "keyup":VK "key":VK (down+up) "char":C
 * Lines may repeat a frame (appended); frames never go backwards.
 * Record (--record F): the human plays a VISIBLE window in real time; every real input message is
 * captured (TranslateMessage'd for its WM_CHAR first), written as the NEXT frame's "m" and
 * delivered through the fake queue at that frame — the same path a replay takes, so the
 * recording replays to the identical state. */
#include "rhost.h"

extern volatile int rh_dispatching;
volatile int rh_os_peek;      /* inside the real PeekMessageA: messages SENT to retail's windows now are the OS's (rh_display.c) */

typedef struct { UINT m; WPARAM w; LPARAM l; } ev_t;
typedef struct { uint32_t frame; int n, cap; ev_t *e; } fev_t;
static fev_t *g_f; static int g_nf, g_capf, g_cur;
static MSG g_q[256]; static int g_nq;         /* the fake queue */
static int g_cx, g_cy;                         /* virtual cursor (client = screen: the window is at 0,0) */
static uint8_t g_keys[256];
static FILE *g_rec; static ev_t g_pend[512]; static int g_npend; static long g_rec_lines;
static long g_injected, g_dropped;
static HKL g_us;

static fev_t *frame_entry(uint32_t f)
{
    if (g_nf && g_f[g_nf - 1].frame == f) return &g_f[g_nf - 1];
    if (g_nf && g_f[g_nf - 1].frame > f) rh_fatal("trace: frame %u goes backwards", f);
    if (g_nf == g_capf) { g_capf = g_capf ? g_capf * 2 : 256; g_f = realloc(g_f, g_capf * sizeof *g_f); }
    fev_t *e = &g_f[g_nf++]; memset(e, 0, sizeof *e); e->frame = f;
    return e;
}
static void add_ev(fev_t *f, UINT m, WPARAM w, LPARAM l)
{
    if (f->n == f->cap) { f->cap = f->cap ? f->cap * 2 : 8; f->e = realloc(f->e, f->cap * sizeof *f->e); }
    f->e[f->n].m = m; f->e[f->n].w = w; f->e[f->n].l = l; f->n++;
}
static int ints_after(const char *line, const char *key, long *v, int max)
{
    const char *p = strstr(line, key);
    if (!p) return 0;
    p = strchr(p + strlen(key), ':');
    if (!p) return 0;
    p++;
    while (*p == ' ') p++;
    int n = 0;
    if (*p == '[') {
        p++;
        while (*p && *p != ']' && n < max) {
            while (*p == ' ' || *p == ',') p++;
            if (*p == ']') break;
            char *e; v[n] = strtol(p, &e, 0); if (e == p) break; n++; p = e;
        }
        return n;
    }
    char *e; v[0] = strtol(p, &e, 0);
    return e != p;
}
static WPARAM mk_state(const uint8_t *k)
{
    return (k[VK_LBUTTON] & 0x80 ? MK_LBUTTON : 0) | (k[VK_RBUTTON] & 0x80 ? MK_RBUTTON : 0) |
           (k[VK_MBUTTON] & 0x80 ? MK_MBUTTON : 0) | (k[VK_SHIFT] & 0x80 ? MK_SHIFT : 0) |
           (k[VK_CONTROL] & 0x80 ? MK_CONTROL : 0);
}
static void parse_line(const char *line, int ln)
{
    long fr;
    if (!ints_after(line, "\"frame\"", &fr, 1)) return;
    fev_t *f = frame_entry((uint32_t)fr);
    const char *mm = strstr(line, "\"m\"");
    if (mm) {   /* [[a,b,c],[a,b,c]] */
        const char *p = strchr(mm, '[');
        if (!p) rh_fatal("trace line %d: bad \"m\"", ln);
        p++;
        while (*p) {
            while (*p == ' ' || *p == ',') p++;
            if (*p != '[') break;
            p++;
            long t[3]; int n = 0;
            while (*p && *p != ']' && n < 3) { while (*p == ' ' || *p == ',') p++; char *e; t[n++] = strtol(p, &e, 0); p = e; }
            if (n != 3) rh_fatal("trace line %d: an \"m\" entry needs [msg,wparam,lparam]", ln);
            while (*p && *p != ']') p++;
            if (*p) p++;
            add_ev(f, (UINT)t[0], (WPARAM)t[1], (LPARAM)t[2]);
        }
    }
    long v[2];
    static const struct { const char *key; UINT down, up; WPARAM btn; } MB[] = {
        { "\"ldown\"", WM_LBUTTONDOWN, 0, MK_LBUTTON }, { "\"lup\"", 0, WM_LBUTTONUP, MK_LBUTTON },
        { "\"rdown\"", WM_RBUTTONDOWN, 0, MK_RBUTTON }, { "\"rup\"", 0, WM_RBUTTONUP, MK_RBUTTON } };
    if (ints_after(line, "\"move\"", v, 2) == 2) add_ev(f, WM_MOUSEMOVE, 0, MAKELPARAM(v[0], v[1]));
    for (size_t k = 0; k < sizeof MB / sizeof *MB; k++)
        if (ints_after(line, MB[k].key, v, 2) == 2) {
            add_ev(f, WM_MOUSEMOVE, 0, MAKELPARAM(v[0], v[1]));
            add_ev(f, MB[k].down ? MB[k].down : MB[k].up, 0, MAKELPARAM(v[0], v[1]));
        }
    if (ints_after(line, "\"keydown\"", v, 1)) add_ev(f, WM_KEYDOWN, (WPARAM)v[0], 1);
    if (ints_after(line, "\"keyup\"", v, 1)) add_ev(f, WM_KEYUP, (WPARAM)v[0], (LPARAM)0xC0000001);
    if (ints_after(line, "\"key\"", v, 1)) { add_ev(f, WM_KEYDOWN, (WPARAM)v[0], 1); add_ev(f, WM_KEYUP, (WPARAM)v[0], (LPARAM)0xC0000001); }
    if (ints_after(line, "\"char\"", v, 1)) add_ev(f, WM_CHAR, (WPARAM)v[0], 1);
}

/* the virtual state follows every message retail is handed (keys: g_keys or a scratch copy) */
static void apply_keys(uint8_t *g_keys, const MSG *m)
{
    switch (m->message) {
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: g_keys[VK_LBUTTON] = 0x80; break;
    case WM_LBUTTONUP: g_keys[VK_LBUTTON] = 0; break;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: g_keys[VK_RBUTTON] = 0x80; break;
    case WM_RBUTTONUP: g_keys[VK_RBUTTON] = 0; break;
    case WM_MBUTTONDOWN: g_keys[VK_MBUTTON] = 0x80; break;
    case WM_MBUTTONUP: g_keys[VK_MBUTTON] = 0; break;
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (m->wParam < 256) {
            if (!(g_keys[m->wParam] & 0x80)) g_keys[m->wParam] ^= 1;   /* toggle bit, like GetKeyState */
            g_keys[m->wParam] |= 0x80;
            if (m->wParam == VK_LSHIFT || m->wParam == VK_RSHIFT) g_keys[VK_SHIFT] |= 0x80;
            if (m->wParam == VK_LCONTROL || m->wParam == VK_RCONTROL) g_keys[VK_CONTROL] |= 0x80;
        }
        break;
    case WM_KEYUP: case WM_SYSKEYUP:
        if (m->wParam < 256) g_keys[m->wParam] &= (uint8_t)~0x80;
        break;
    }
}
static void apply(const MSG *m)
{
    if (m->message >= WM_MOUSEFIRST && m->message <= WM_MOUSELAST && m->message != WM_MOUSEWHEEL) {
        g_cx = (short)LOWORD(m->lParam); g_cy = (short)HIWORD(m->lParam);
    }
    apply_keys(g_keys, m);
}

static void enqueue(const ev_t *e)
{
    if (g_nq == (int)(sizeof g_q / sizeof *g_q)) rh_fatal("rh_input: more than %d queued messages", g_nq);
    HWND h = rh_game_hwnd();
    if (!h) { rh_log("input: no game window yet for msg %#x (frame %u): dropped\n", e->m, g_frame); return; }
    MSG *m = &g_q[g_nq++];
    memset(m, 0, sizeof *m);
    m->hwnd = h; m->message = e->m; m->wParam = e->w; m->lParam = e->l;
    if (e->m >= WM_MOUSEFIRST && e->m <= WM_MOUSELAST && e->m != WM_MOUSEWHEEL && !e->w) {
        /* sugar entries carry no button state: the state this message leaves, like the real thing
         * (computed on a scratch copy: the virtual state changes only when retail takes the message) */
        uint8_t k[256]; memcpy(k, g_keys, 256);
        for (int i = 0; i < g_nq - 1; i++) apply_keys(k, &g_q[i]);
        apply_keys(k, m);
        m->wParam = mk_state(k);
    }
    g_injected++;
    if (O.live) rh_live_note(g_frame, m->message, m->wParam, m->lParam);
}

/* at each present (and once at start): frame `frame`'s events into the fake queue */
void rh_input_frame(uint32_t frame)
{
    if (O.record) {
        if (g_npend) {
            fprintf(g_rec, "{\"frame\":%u,\"m\":[", frame);
            for (int i = 0; i < g_npend; i++) {
                fprintf(g_rec, "%s[%u,%lu,%ld]", i ? "," : "", g_pend[i].m, (unsigned long)g_pend[i].w, (long)g_pend[i].l);
                enqueue(&g_pend[i]);
            }
            fprintf(g_rec, "]}\n"); fflush(g_rec);
            g_rec_lines++;
            g_npend = 0;
        }
        return;
    }
    while (g_cur < g_nf && g_f[g_cur].frame < frame) g_cur++;
    if (g_cur < g_nf && g_f[g_cur].frame == frame) {
        for (int i = 0; i < g_f[g_cur].n; i++) enqueue(&g_f[g_cur].e[i]);
        if (O.log_input) rh_log("input f%u: %d message(s)\n", frame, g_f[g_cur].n);
        g_cur++;
    }
}
uint32_t rh_input_last_frame(void) { return g_nf ? g_f[g_nf - 1].frame : 0; }

static int is_input(UINT m)
{
    return (m >= WM_KEYFIRST && m <= WM_KEYLAST) || (m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) ||
           (m >= WM_NCMOUSEMOVE && m <= WM_NCXBUTTONDBLCLK) || m == WM_MOUSEHOVER || m == WM_MOUSELEAVE ||
           m == WM_NCMOUSEHOVER || m == WM_NCMOUSELEAVE || m == WM_INPUT || m == WM_HOTKEY;
}
/* registered messages (0xC000..0xFFFF) retail posted itself: the only ones of that range it may receive. The ids
 * retail gets are rhost's fixed ones (rhost.c), never registered with Windows, so an OS-posted registered message
 * (a --show window's "TaskbarButtonCreated", ...) can carry the same number as one of retail's */
static struct { HWND h; UINT m; WPARAM w; LPARAM l; } g_rposts[64]; static int g_nrposts;
static BOOL WINAPI my_PostMessageA(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m >= 0xC000 && m <= 0xFFFF) {
        if (g_nrposts == 64) rh_fatal("rh_input: more than 64 pending registered-message posts");
        g_rposts[g_nrposts].h = h; g_rposts[g_nrposts].m = m; g_rposts[g_nrposts].w = w; g_rposts[g_nrposts].l = l; g_nrposts++;
    }
    return PostMessageA(h, m, w, l);
}
static int retail_posted(const MSG *m)
{
    for (int i = 0; i < g_nrposts; i++)
        if (g_rposts[i].h == m->hwnd && g_rposts[i].m == m->message && g_rposts[i].w == m->wParam && g_rposts[i].l == m->lParam) {
            g_rposts[i] = g_rposts[--g_nrposts];
            return 1;
        }
    return 0;
}
/* real-queue messages retail must not see (OS-originated: nondeterministic) */
static int drop(MSG *m)
{
    if (m->message >= 0xC000 && m->message <= 0xFFFF && !retail_posted(m)) {
        if (O.log_win) rh_log("os-posted %04x to %p dropped (frame %u)\n", m->message, (void *)m->hwnd, g_frame);
        return 1;
    }
    if (is_input(m->message)) {
        if (O.record && m->hwnd == rh_game_hwnd() && !(m->message >= WM_NCMOUSEMOVE && m->message <= WM_NCXBUTTONDBLCLK)) {
            if ((m->message == WM_SYSKEYDOWN && m->wParam == VK_F4) || (m->message == WM_KEYDOWN && m->wParam == VK_PAUSE))
                rh_finish("record-stop");   /* Alt+F4 / Pause ends a recording */
            if (m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN) TranslateMessage(m);   /* its WM_CHAR comes next */
            if (g_npend < (int)(sizeof g_pend / sizeof *g_pend)) {
                g_pend[g_npend].m = m->message; g_pend[g_npend].w = m->wParam; g_pend[g_npend].l = m->lParam; g_npend++;
            }
        }
        return 1;
    }
    switch (m->message) {
    case WM_PAINT: case WM_NCPAINT: ValidateRect(m->hwnd, NULL); return 1;
    case WM_TIMER: case 0x0118 /* WM_SYSTIMER */: case WM_DISPLAYCHANGE: case WM_SETTINGCHANGE: case WM_DEVICECHANGE:
    case WM_THEMECHANGED: case WM_SYSCOLORCHANGE: case WM_INPUTLANGCHANGEREQUEST: case WM_INPUTLANGCHANGE:
    case WM_POWERBROADCAST: case WM_DWMCOMPOSITIONCHANGED:
        return 1;
    }
    return 0;
}
static int matches(const MSG *m, HWND h, UINT lo, UINT hi)
{
    if (h && h != (HWND)-1 && m->hwnd != h && !IsChild(h, m->hwnd)) return 0;
    if (lo || hi) return m->message >= lo && m->message <= hi;
    return 1;
}
static void stamp(MSG *m) { m->time = rh_vnow(); m->pt.x = g_cx; m->pt.y = g_cy; }

static BOOL WINAPI my_PeekMessageA(LPMSG m, HWND h, UINT lo, UINT hi, UINT rm)
{
    for (int i = 0; i < g_nq; i++) if (matches(&g_q[i], h, lo, hi)) {
        *m = g_q[i];
        stamp(m);
        if (rm & PM_REMOVE) { memmove(&g_q[i], &g_q[i + 1], (g_nq - i - 1) * sizeof *g_q); g_nq--; apply(m); }
        return TRUE;
    }
    for (;;) {
        rh_os_peek++;
        BOOL got = PeekMessageA(m, h, lo, hi, rm);
        rh_os_peek--;
        if (!got) return FALSE;
        if (!drop(m)) {
            if (O.log_win) rh_log("real-queue %04x to %p wp %lx (frame %u)\n", m->message, (void *)m->hwnd, (unsigned long)m->wParam, g_frame);
            stamp(m); return TRUE;
        }
        g_dropped++;
        if (!(rm & PM_REMOVE)) { MSG t; rh_os_peek++; PeekMessageA(&t, m->hwnd, m->message, m->message, PM_REMOVE | PM_NOYIELD); rh_os_peek--; }
    }
}
static BOOL WINAPI my_GetMessageA(LPMSG m, HWND h, UINT lo, UINT hi)
{
    for (;;) {
        if (my_PeekMessageA(m, h, lo, hi, PM_REMOVE)) return m->message != WM_QUIT;
        rh_os_peek++; WaitMessage(); rh_os_peek--;   /* only reached when retail itself expects to block */
    }
}
static LRESULT WINAPI my_DispatchMessageA(const MSG *m)
{
    int scripted = is_input(m->message);
    if (scripted) rh_dispatching++;
    LRESULT r = DispatchMessageA(m);
    if (scripted) rh_dispatching--;
    return r;
}
static BOOL WINAPI my_TranslateMessage(const MSG *m) { return m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN; }
static DWORD WINAPI my_GetMessagePos(void) { return MAKELONG(g_cx, g_cy); }
static LONG WINAPI my_GetMessageTime(void) { return (LONG)rh_vnow(); }
static BOOL WINAPI my_GetCursorPos(LPPOINT p) { p->x = g_cx; p->y = g_cy; return TRUE; }
static BOOL WINAPI my_SetCursorPos(int x, int y) { g_cx = x; g_cy = y; return TRUE; }
static SHORT WINAPI my_GetKeyState(int vk) { return vk >= 0 && vk < 256 ? (SHORT)((g_keys[vk] & 0x80 ? 0x8000 : 0) | (g_keys[vk] & 1)) : 0; }
static SHORT WINAPI my_GetAsyncKeyState(int vk) { return vk >= 0 && vk < 256 && (g_keys[vk] & 0x80) ? (SHORT)0x8000 : 0; }
static BOOL WINAPI my_GetKeyboardState(PBYTE k) { memcpy(k, g_keys, 256); return TRUE; }
static int WINAPI my_ToAscii(UINT vk, UINT sc, const BYTE *ks, LPWORD out, UINT fl)
{
    if (!g_us) g_us = LoadKeyboardLayoutA("00000409", KLF_NOTELLSHELL);
    return ToAsciiEx(vk, sc, ks, out, fl, g_us);
}

/* --live: a message from the live server, delivered from the next pump (the movie records it at frame g_frame) */
void rh_input_inject(UINT m, WPARAM w, LPARAM l) { ev_t e = { m, w, l }; enqueue(&e); }
int rh_input_trace_done(uint32_t frame) { return frame >= rh_input_last_frame(); }
/* --live: the start trace has been replayed (to --live-until): its later lines must not reach the game */
void rh_input_trace_stop(void) { g_cur = g_nf; }

void rh_input_install(void)
{
    if (O.record) {
        g_rec = fopen(O.record, "w");
        if (!g_rec) rh_fatal("cannot write %s", O.record);
        fprintf(g_rec, "# rhost record (Patrician 3): {\"frame\":N,\"m\":[[msg,wparam,lparam],..]} delivered to the game window at frame N\n");
        fflush(g_rec);
    } else if (O.trace) {
        FILE *f = fopen(O.trace, "r");
        if (!f) rh_fatal("cannot read trace %s", O.trace);
        static char line[1 << 16]; int ln = 0;
        while (fgets(line, sizeof line, f)) {
            ln++;
            char *p = line; while (*p == ' ' || *p == '\t') p++;
            if (*p == '{') parse_line(p, ln);
        }
        fclose(f);
        int nev = 0; for (int i = 0; i < g_nf; i++) nev += g_f[i].n;
        rh_log("trace: %d frame entries, %d messages, last frame %u\n", g_nf, nev, rh_input_last_frame());
    }
    rh_snap_register("input.q", g_q, sizeof g_q); rh_snap_register("input.nq", &g_nq, sizeof g_nq);
    rh_snap_register("input.cur", &g_cur, sizeof g_cur); rh_snap_register("input.cxy", &g_cx, sizeof g_cx);
    rh_snap_register("input.cy", &g_cy, sizeof g_cy); rh_snap_register("input.keys", g_keys, sizeof g_keys);
    rh_snap_register("input.rposts", g_rposts, sizeof g_rposts); rh_snap_register("input.nrposts", &g_nrposts, sizeof g_nrposts);
    rh_snap_register("input.inj", &g_injected, sizeof g_injected); rh_snap_register("input.drop", &g_dropped, sizeof g_dropped);
    iat_override("PeekMessageA", my_PeekMessageA);
    iat_override("PostMessageA", my_PostMessageA);
    iat_override("GetMessageA", my_GetMessageA);
    iat_override("DispatchMessageA", my_DispatchMessageA);
    iat_override("TranslateMessage", my_TranslateMessage);
    iat_override("GetMessagePos", my_GetMessagePos);
    iat_override("GetMessageTime", my_GetMessageTime);
    iat_override("GetCursorPos", my_GetCursorPos);
    iat_override("SetCursorPos", my_SetCursorPos);
    iat_override("GetKeyState", my_GetKeyState);
    iat_override("GetAsyncKeyState", my_GetAsyncKeyState);
    iat_override("GetKeyboardState", my_GetKeyboardState);
    iat_override("ToAscii", my_ToAscii);
}

void rh_input_finish(void)
{
    if (g_rec) { fprintf(g_rec, "{\"frame\":%u,\"end\":1}\n", g_frame); fclose(g_rec); g_rec = NULL; }
}
const char *rh_input_status(void)
{
    static char b[128];
    if (O.record) snprintf(b, sizeof b, "recorded=%ld", g_rec_lines);
    else snprintf(b, sizeof b, "trace_frames=%d injected=%ld dropped=%ld complete=%d", g_nf, g_injected, g_dropped,
                  g_nf ? (g_frame >= rh_input_last_frame()) : 1);
    return b;
}
