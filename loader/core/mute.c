/* mute.c: [dev] mute = on, for test runs beside a person: the game finds no sound device.  Its sound library (mss32.dll) knows two ways to one,
 * DirectSound and waveOut, and the films use the same. */
#include "om.h"
#include <mmsystem.h>

extern void *om_wm_fn[]; extern const char *const om_wm_name[]; extern const int om_wm_count;

static MMRESULT WINAPI no_open(void *h, UINT id, void *fmt, DWORD_PTR a, DWORD_PTR b, DWORD how) { (void)h, (void)id, (void)fmt, (void)a, (void)b, (void)how; return MMSYSERR_NODRIVER; }
static MMRESULT WINAPI no_midi(void *h, UINT id, DWORD_PTR a, DWORD_PTR b, DWORD how) { (void)h, (void)id, (void)a, (void)b, (void)how; return MMSYSERR_NODRIVER; }
static BOOL WINAPI no_sound(const void *name, HMODULE m, DWORD how) { (void)name, (void)m, (void)how; return FALSE; }
static HRESULT WINAPI no_ds(const GUID *id, void **ds, void *outer) { (void)id, (void)outer; if (ds) *ds = NULL; return (HRESULT)0x88780078; }      /* DSERR_NODRIVER */

void om_mute_init(void)
{
    static const struct { const char *name; void *fn; } stop[] = { { "waveOutOpen", no_open }, { "midiOutOpen", no_midi }, { "midiStreamOpen", no_open }, { "PlaySoundA", no_sound }, { "PlaySoundW", no_sound } };
    if (!om_get_int("dev", "mute", 0)) return;
    int n = 0;
    for (int i = 0; i < om_wm_count; i++) for (unsigned k = 0; k < sizeof stop / sizeof *stop; k++)
        if (om_wm_name[i] && !strcmp(om_wm_name[i], stop[k].name)) om_wm_fn[i] = stop[k].fn, n++;
    HMODULE ds = LoadLibraryA("dsound.dll");
    static void *was[2];
    static const char *const create[] = { "DirectSoundCreate", "DirectSoundCreate8" };
    for (int i = 0; i < 2; i++) {
        void *f = ds ? (void *)GetProcAddress(ds, create[i]) : NULL;
        if (f) n += om_hook((uint32_t)(uintptr_t)f, (void *)no_ds, &was[i]);
    }
    om_log("mute: %d of 7 ways to a sound device are closed", n);
}
