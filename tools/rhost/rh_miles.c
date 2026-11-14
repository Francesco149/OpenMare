/* rh_miles.c — mss32.dll (Miles Sound System 6) replaced by a silent, virtual-time model.
 *
 * Real Miles mixes on its own timer thread at wall-clock speed: when a stream or sample reports
 * SMP_DONE (and the music manager 0x442180 closes it / picks the next track) depended on the
 * machine. Retail imports 43 AIL_ functions (only Patrician3.exe: no game DLL links mss32); each
 * is implemented here over handle objects at fixed addresses (rh_fixed_alloc) whose playback
 * position is a pure function of the virtual clock:
 *   position = (now - started) + offset, one pass = the data's duration (MP3: every frame header
 *   counted; WAV: data bytes / byte rate), loop count 1 by default, 0 = forever; done after the
 *   last pass → SMP_DONE. Paused (AIL_pause_stream / AIL_stop_sample) holds the position.
 * The device handshake (0x441e10) succeeds like a real DirectSound device: AIL_waveOutOpen
 * returns 0, AIL_digital_configuration names "DirectSound" (not "Emulated"), the one filter
 * enumerated is "LowPass Filter". Buffers (AIL_mem_alloc_lock, AIL_file_read) come from the heap
 * arena. Nothing is ever audible. */
#include "rhost.h"

#define SMP_FREE 1
#define SMP_DONE 2
#define SMP_PLAYING 4
#define SMP_STOPPED 8

typedef struct {
    int kind;                 /* 1 driver, 2 sample, 3 stream, 4 filter */
    int live, status, vol, pan, loops;
    uint32_t dur, t0, pos0;   /* one pass (ms); virtual start; position at t0 */
    char name[96];
} mobj_t;
#define MAXOBJ 96
static mobj_t *g_obj;             /* fixed-address pool: retail stores these pointers */
static int g_nobj;
static long g_calls, g_opens;
static int g_prefs[64];

/* the playback state as one blob (rh_shadow_ex: both phases start from the same Miles state, retail's is kept) */
#define MILES_STATE_N (MAXOBJ * sizeof(mobj_t) + sizeof(int))
size_t rh_miles_state_size(void) { return MILES_STATE_N; }
void rh_miles_state_save(void *b)
{
    if (g_obj) memcpy(b, g_obj, MAXOBJ * sizeof *g_obj); else memset(b, 0, MAXOBJ * sizeof(mobj_t));
    memcpy((uint8_t *)b + MAXOBJ * sizeof(mobj_t), &g_nobj, sizeof g_nobj);
}
void rh_miles_state_restore(const void *b)
{
    if (g_obj) memcpy(g_obj, b, MAXOBJ * sizeof *g_obj);
    memcpy(&g_nobj, (const uint8_t *)b + MAXOBJ * sizeof(mobj_t), sizeof g_nobj);
}

static mobj_t *alloc_obj(int kind)
{
    if (!g_obj) g_obj = rh_fixed_alloc(MAXOBJ * sizeof *g_obj);
    for (int i = 0; i < MAXOBJ; i++) if (!g_obj[i].live) {   /* lowest free slot: deterministic reuse */
        mobj_t *o = &g_obj[i];
        memset(o, 0, sizeof *o);
        o->live = 1; o->kind = kind; o->status = SMP_DONE; o->vol = 127; o->pan = 64; o->loops = 1;
        if (i >= g_nobj) g_nobj = i + 1;
        return o;
    }
    rh_fatal("rh_miles: more than %d live Miles handles", MAXOBJ);
    return NULL;
}
static mobj_t *obj(uint32_t h, int kind)
{
    mobj_t *o = (mobj_t *)(uintptr_t)h;
    if (!g_obj || o < g_obj || o >= g_obj + MAXOBJ || !o->live || (kind && o->kind != kind)) return NULL;
    return o;
}

/* ---- durations ---- */
static uint32_t mp3_ms(const uint8_t *b, uint32_t n)
{
    static const int BR[2][16] = { { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 },   /* MPEG1 L3 */
                                   { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 } };     /* MPEG2/2.5 L3 */
    static const int SR[3][3] = { { 44100, 48000, 32000 }, { 22050, 24000, 16000 }, { 11025, 12000, 8000 } };
    uint32_t i = 0;
    if (n >= 10 && !memcmp(b, "ID3", 3)) i = 10 + ((b[6] & 0x7f) << 21 | (b[7] & 0x7f) << 14 | (b[8] & 0x7f) << 7 | (b[9] & 0x7f));
    double sec = 0;
    while (i + 4 <= n) {
        if (b[i] != 0xff || (b[i + 1] & 0xe0) != 0xe0) { i++; continue; }
        int ver = (b[i + 1] >> 3) & 3, layer = (b[i + 1] >> 1) & 3, bri = b[i + 2] >> 4, sri = (b[i + 2] >> 2) & 3, pad = (b[i + 2] >> 1) & 1;
        if (ver == 1 || layer != 1 || bri == 0 || bri == 15 || sri == 3) { i++; continue; }   /* Layer III only */
        int v = ver == 3 ? 0 : ver == 2 ? 1 : 2;
        int sr = SR[v][sri], br = BR[v ? 1 : 0][bri] * 1000;
        int spf = v ? 576 : 1152;
        uint32_t len = (uint32_t)(spf / 8 * br / sr + pad);
        if (len < 4) { i++; continue; }
        sec += (double)spf / sr;
        i += len;
    }
    return (uint32_t)(sec * 1000.0 + 0.5);
}
static uint32_t wav_ms(const uint8_t *b, uint32_t n)
{
    if (n < 12 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) return 0;
    uint32_t rate = 0, data = 0;
    for (uint32_t i = 12; i + 8 <= n; ) {
        uint32_t sz = *(const uint32_t *)(b + i + 4);
        if (!memcmp(b + i, "fmt ", 4) && i + 16 <= n) rate = *(const uint32_t *)(b + i + 16);
        if (!memcmp(b + i, "data", 4)) data = sz;
        i += 8 + sz + (sz & 1);
    }
    return rate ? (uint32_t)((uint64_t)data * 1000u / rate) : 0;
}
static uint32_t data_ms(const uint8_t *b, uint32_t n, const char *hint)
{
    if (n >= 4 && !memcmp(b, "RIFF", 4)) return wav_ms(b, n);
    if (hint && (strstr(hint, "wav") || strstr(hint, "WAV"))) return wav_ms(b, n);
    return mp3_ms(b, n);
}
static uint32_t file_ms(const char *path)
{
    char buf[MAX_PATH];
    const char *q = rh_files_resolve(path, 0, buf, sizeof buf);
    FILE *f = fopen(q, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(n > 0 ? n : 1);
    uint32_t ms = fread(b, 1, n, f) == (size_t)n ? data_ms(b, (uint32_t)n, path) : 0;
    fclose(f); free(b);
    return ms;
}

/* ---- the playback clock ---- */
static void settle(mobj_t *o)
{
    if (o->status != SMP_PLAYING) return;
    if (!o->dur) { o->status = SMP_DONE; o->pos0 = 0; return; }
    uint32_t el = rh_vnow() - o->t0 + o->pos0;
    if (o->loops && el >= o->dur * (uint32_t)o->loops) { o->status = SMP_DONE; o->pos0 = o->dur; }
}
static uint32_t pos_of(mobj_t *o)
{
    settle(o);
    if (o->status != SMP_PLAYING) return o->pos0;
    uint32_t el = rh_vnow() - o->t0 + o->pos0;
    return o->dur ? el % o->dur : 0;
}
static void play_from(mobj_t *o, uint32_t pos) { o->status = SMP_PLAYING; o->pos0 = pos; o->t0 = rh_vnow(); settle(o); }
static void hold(mobj_t *o, int status) { if (o->status == SMP_PLAYING) o->pos0 = pos_of(o); if (o->status == SMP_PLAYING || status == SMP_DONE) o->status = status; }

#define LOGC(...) do { g_calls++; if (O.log_miles) rh_log(__VA_ARGS__); } while (0)

/* ---- the API ---- */
static int32_t WINAPI ail_startup(void) { LOGC("AIL_startup\n"); return 1; }
static void WINAPI ail_shutdown(void) { LOGC("AIL_shutdown\n"); }
static char *WINAPI ail_last_error(void) { static char e[] = ""; return e; }
static char *WINAPI ail_set_redist_directory(char *d) { static char prev[] = ""; (void)d; return prev; }
static int32_t WINAPI ail_set_preference(uint32_t n, int32_t v) { int32_t o = n < 64 ? g_prefs[n] : 0; if (n < 64) g_prefs[n] = v; return o; }
static int32_t WINAPI ail_get_preference(uint32_t n) { return n < 64 ? g_prefs[n] : 0; }
static int32_t WINAPI ail_waveOutOpen(uint32_t *drv, void **hwo, int32_t id, void *fmt)
{
    (void)id; (void)fmt;
    *drv = (uint32_t)(uintptr_t)alloc_obj(1);
    if (hwo) *hwo = NULL;
    LOGC("AIL_waveOutOpen -> %08x\n", *drv);
    return 0;
}
static void WINAPI ail_waveOutClose(uint32_t drv) { mobj_t *o = obj(drv, 1); if (o) o->live = 0; }
static int32_t WINAPI ail_digital_configuration(uint32_t drv, int32_t *rate, int32_t *format, char *s)
{
    (void)drv;
    if (rate) *rate = 22050;
    if (format) *format = 3;   /* DIG_F_STEREO_16 */
    if (s) strcpy(s, "DirectSound");
    return 1;
}
static void WINAPI ail_set_digital_master_volume(uint32_t drv, int32_t v) { (void)drv; (void)v; }
static uint32_t WINAPI ail_allocate_sample_handle(uint32_t drv) { (void)drv; return (uint32_t)(uintptr_t)alloc_obj(2); }
static void WINAPI ail_release_sample_handle(uint32_t s) { mobj_t *o = obj(s, 2); if (o) o->live = 0; }
static void WINAPI ail_init_sample(uint32_t s)
{
    mobj_t *o = obj(s, 2); if (!o) return;
    o->status = SMP_DONE; o->vol = 127; o->pan = 64; o->loops = 1; o->dur = 0; o->pos0 = 0;
}
static int32_t WINAPI ail_set_sample_file(uint32_t s, const void *img, int32_t block)
{
    (void)block;
    mobj_t *o = obj(s, 2); if (!o || !img) return 0;
    const uint8_t *b = img;
    uint32_t n = !memcmp(b, "RIFF", 4) ? *(const uint32_t *)(b + 4) + 8 : 0;
    o->dur = wav_ms(b, n); o->pos0 = 0; o->status = SMP_DONE;
    LOGC("AIL_set_sample_file %08x %ums\n", s, o->dur);
    return 1;
}
static int32_t WINAPI ail_set_named_sample_file(uint32_t s, const char *suffix, const void *img, int32_t size, int32_t block)
{
    (void)block;
    mobj_t *o = obj(s, 2); if (!o || !img) return 0;
    o->dur = data_ms(img, (uint32_t)size, suffix); o->pos0 = 0; o->status = SMP_DONE;
    LOGC("AIL_set_named_sample_file %08x %s %d bytes %ums\n", s, suffix ? suffix : "", size, o->dur);
    return 1;
}
static void WINAPI ail_start_sample(uint32_t s) { mobj_t *o = obj(s, 2); if (o) play_from(o, 0); }
static void WINAPI ail_stop_sample(uint32_t s) { mobj_t *o = obj(s, 2); if (o) hold(o, SMP_STOPPED); }
static void WINAPI ail_end_sample(uint32_t s) { mobj_t *o = obj(s, 2); if (o) { hold(o, SMP_DONE); o->status = SMP_DONE; } }
static uint32_t WINAPI ail_sample_status(uint32_t s) { mobj_t *o = obj(s, 2); if (!o) return SMP_FREE; settle(o); return (uint32_t)o->status; }
static void WINAPI ail_sample_ms_position(uint32_t s, int32_t *total, int32_t *cur)
{
    mobj_t *o = obj(s, 2);
    if (total) *total = o ? (int32_t)o->dur : 0;
    if (cur) *cur = o ? (int32_t)pos_of(o) : 0;
}
static void WINAPI ail_set_sample_volume(uint32_t s, int32_t v) { mobj_t *o = obj(s, 2); if (o) o->vol = v; }
static int32_t WINAPI ail_sample_volume(uint32_t s) { mobj_t *o = obj(s, 2); return o ? o->vol : 0; }
static void WINAPI ail_set_sample_pan(uint32_t s, int32_t v) { mobj_t *o = obj(s, 2); if (o) o->pan = v; }
static int32_t WINAPI ail_sample_pan(uint32_t s) { mobj_t *o = obj(s, 2); return o ? o->pan : 64; }
static uint32_t WINAPI ail_set_sample_processor(uint32_t s, int32_t stage, uint32_t prov) { (void)s; (void)stage; (void)prov; return 0; }
static int32_t WINAPI ail_set_filter_sample_preference(uint32_t s, const char *name, const void *v) { (void)s; (void)name; (void)v; return 0; }
static int32_t WINAPI ail_enumerate_filter_sample_attributes(uint32_t p, uint32_t *next, void *dest) { (void)p; (void)next; (void)dest; return 0; }
static int32_t WINAPI ail_enumerate_filters(uint32_t *next, uint32_t *prov, char **name)
{
    static mobj_t *flt; static char nm[] = "LowPass Filter";
    if (*next) return 0;
    if (!flt) flt = alloc_obj(4);
    *prov = (uint32_t)(uintptr_t)flt; *name = nm; *next = 1;
    return 1;
}
static int32_t WINAPI ail_open_filter(uint32_t prov, uint32_t drv) { (void)prov; (void)drv; return 1; }
static uint32_t WINAPI ail_open_stream(uint32_t drv, const char *file, int32_t mem)
{
    (void)drv; (void)mem;
    mobj_t *o = alloc_obj(3);
    o->dur = file_ms(file);
    o->status = SMP_STOPPED;
    snprintf(o->name, sizeof o->name, "%s", file ? file : "");
    g_opens++;
    LOGC("AIL_open_stream %s -> %08x %ums (frame %u)\n", file ? file : "", (uint32_t)(uintptr_t)o, o->dur, g_frame);
    if (!o->dur) rh_log("miles: stream %s has no duration (missing or not MP3/WAV)\n", file ? file : "");
    return (uint32_t)(uintptr_t)o;
}
static void WINAPI ail_close_stream(uint32_t s) { mobj_t *o = obj(s, 3); if (o) o->live = 0; }
static void WINAPI ail_start_stream(uint32_t s) { mobj_t *o = obj(s, 3); if (o) play_from(o, 0); }
static void WINAPI ail_pause_stream(uint32_t s, int32_t on)
{
    mobj_t *o = obj(s, 3); if (!o) return;
    if (on) hold(o, SMP_STOPPED);
    else if (o->status == SMP_STOPPED) play_from(o, o->pos0);
}
static void WINAPI ail_set_stream_loop_count(uint32_t s, int32_t n)
{
    mobj_t *o = obj(s, 3); if (!o) return;
    uint32_t p = pos_of(o); o->loops = n;
    if (o->status == SMP_PLAYING) { o->pos0 = p; o->t0 = rh_vnow(); }
}
static int32_t WINAPI ail_stream_status(uint32_t s) { mobj_t *o = obj(s, 3); if (!o) return SMP_FREE; settle(o); return o->status; }
static void WINAPI ail_stream_ms_position(uint32_t s, int32_t *total, int32_t *cur)
{
    mobj_t *o = obj(s, 3);
    if (total) *total = o ? (int32_t)o->dur : 0;
    if (cur) *cur = o ? (int32_t)pos_of(o) : 0;
}
static void WINAPI ail_set_stream_ms_position(uint32_t s, int32_t ms)
{
    mobj_t *o = obj(s, 3); if (!o) return;
    uint32_t p = o->dur && (uint32_t)ms > o->dur ? o->dur : (uint32_t)(ms < 0 ? 0 : ms);
    if (o->status == SMP_PLAYING) play_from(o, p); else o->pos0 = p;
}
static void WINAPI ail_set_stream_volume(uint32_t s, int32_t v) { mobj_t *o = obj(s, 3); if (o) o->vol = v; }
static int32_t WINAPI ail_stream_volume(uint32_t s) { mobj_t *o = obj(s, 3); return o ? o->vol : 0; }
static int32_t WINAPI ail_service_stream(uint32_t s, int32_t fill) { (void)s; (void)fill; return 0; }
static void *WINAPI ail_mem_alloc_lock(uint32_t n) { return rh_arena_alloc(n, 0); }
static void WINAPI ail_mem_free_lock(void *p) { rh_arena_free(p); }
static void *WINAPI ail_file_read(const char *file, void *dest)
{
    char buf[MAX_PATH];
    const char *q = rh_files_resolve(file, 0, buf, sizeof buf);
    FILE *f = fopen(q, "rb");
    if (!f) { LOGC("AIL_file_read %s: missing\n", file); return NULL; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *out;
    if (dest == (void *)(intptr_t)-1) { out = rh_arena_alloc((uint32_t)n + 4, 0); *(int32_t *)out = (int32_t)n; if (fread(out + 4, 1, n, f) != (size_t)n) n = -1; }
    else { out = dest ? dest : rh_arena_alloc((uint32_t)n, 0); if (fread(out, 1, n, f) != (size_t)n) n = -1; }
    fclose(f);
    LOGC("AIL_file_read %s %ld bytes -> %p\n", file, n, (void *)out);
    return n < 0 ? NULL : out;
}

static const struct { const char *name; void *fn; } EXPORTS[] = {
    { "_AIL_startup@0", (void *)ail_startup }, { "_AIL_shutdown@0", (void *)ail_shutdown },
    { "_AIL_last_error@0", (void *)ail_last_error }, { "_AIL_set_redist_directory@4", (void *)ail_set_redist_directory },
    { "_AIL_set_preference@8", (void *)ail_set_preference }, { "_AIL_get_preference@4", (void *)ail_get_preference },
    { "_AIL_waveOutOpen@16", (void *)ail_waveOutOpen }, { "_AIL_waveOutClose@4", (void *)ail_waveOutClose },
    { "_AIL_digital_configuration@16", (void *)ail_digital_configuration },
    { "_AIL_set_digital_master_volume@8", (void *)ail_set_digital_master_volume },
    { "_AIL_allocate_sample_handle@4", (void *)ail_allocate_sample_handle }, { "_AIL_release_sample_handle@4", (void *)ail_release_sample_handle },
    { "_AIL_init_sample@4", (void *)ail_init_sample }, { "_AIL_set_sample_file@12", (void *)ail_set_sample_file },
    { "_AIL_set_named_sample_file@20", (void *)ail_set_named_sample_file }, { "_AIL_start_sample@4", (void *)ail_start_sample },
    { "_AIL_stop_sample@4", (void *)ail_stop_sample }, { "_AIL_end_sample@4", (void *)ail_end_sample },
    { "_AIL_sample_status@4", (void *)ail_sample_status }, { "_AIL_sample_ms_position@12", (void *)ail_sample_ms_position },
    { "_AIL_set_sample_volume@8", (void *)ail_set_sample_volume }, { "_AIL_sample_volume@4", (void *)ail_sample_volume },
    { "_AIL_set_sample_pan@8", (void *)ail_set_sample_pan }, { "_AIL_sample_pan@4", (void *)ail_sample_pan },
    { "_AIL_set_sample_processor@12", (void *)ail_set_sample_processor },
    { "_AIL_set_filter_sample_preference@12", (void *)ail_set_filter_sample_preference },
    { "_AIL_enumerate_filter_sample_attributes@12", (void *)ail_enumerate_filter_sample_attributes },
    { "_AIL_enumerate_filters@12", (void *)ail_enumerate_filters }, { "_AIL_open_filter@8", (void *)ail_open_filter },
    { "_AIL_open_stream@12", (void *)ail_open_stream }, { "_AIL_close_stream@4", (void *)ail_close_stream },
    { "_AIL_start_stream@4", (void *)ail_start_stream }, { "_AIL_pause_stream@8", (void *)ail_pause_stream },
    { "_AIL_set_stream_loop_count@8", (void *)ail_set_stream_loop_count }, { "_AIL_stream_status@4", (void *)ail_stream_status },
    { "_AIL_stream_ms_position@12", (void *)ail_stream_ms_position }, { "_AIL_set_stream_ms_position@8", (void *)ail_set_stream_ms_position },
    { "_AIL_set_stream_volume@8", (void *)ail_set_stream_volume }, { "_AIL_stream_volume@4", (void *)ail_stream_volume },
    { "_AIL_service_stream@8", (void *)ail_service_stream }, { "_AIL_mem_alloc_lock@4", (void *)ail_mem_alloc_lock },
    { "_AIL_mem_free_lock@4", (void *)ail_mem_free_lock }, { "_AIL_file_read@8", (void *)ail_file_read },
};
void *rh_miles_export(const char *name)
{
    static int reg;
    if (!reg) {   /* the objects live in the fixed page (tracked by savestates); the counters here */
        reg = 1;
        rh_snap_register("miles.nobj", &g_nobj, sizeof g_nobj); rh_snap_register("miles.calls", &g_calls, sizeof g_calls);
        rh_snap_register("miles.opens", &g_opens, sizeof g_opens); rh_snap_register("miles.prefs", g_prefs, sizeof g_prefs);
    }
    if (!name) return NULL;
    for (size_t i = 0; i < sizeof EXPORTS / sizeof *EXPORTS; i++) if (!strcmp(EXPORTS[i].name, name)) return EXPORTS[i].fn;
    return NULL;
}
void rh_miles_report(void)
{
    int live[5] = {0};
    for (int i = 0; i < g_nobj; i++) if (g_obj[i].live) live[g_obj[i].kind]++;
    rh_log("miles: %ld calls, %ld streams opened; live: %d driver %d samples %d streams\n", g_calls, g_opens, live[1], live[2], live[3]);
}
