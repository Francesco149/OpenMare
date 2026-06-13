/* OpenMare native Trace Studio — resident SGL replay core.
 *
 * Opens an sgltrace container, brings up a real SGL screen ONCE (reusing the
 * port's proven sgl.c + winhook.c bring-up), recreates every captured source
 * bitmap ONCE, and indexes each kept frame's byte range. render(idx) re-issues
 * just that frame's sgl call section into the live secondary surface and reads it
 * back — SGL software-rasterizes deterministically ⇒ bit-exact. Resident so the
 * device + textures are created once; per-render is just the call re-issue +
 * readback (the fast scrub path).
 */
#ifndef OMREPLAY_CORE_H
#define OMREPLAY_CORE_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OmReplay OmReplay;

/* dll_path = the REAL SGL renderer to load (e.g. "ddraw_Dll_orig.dll"). The
 * process must already be CD'd to the game dir (for the ddraw.dll wrapper +
 * assets). On failure returns NULL and fills err. */
OmReplay *omreplay_open(const char *cap_path, const char *dll_path, char *err, int errlen);

int omreplay_count (const OmReplay *r);   /* kept-frame count */
int omreplay_width (const OmReplay *r);   /* readback width  (secondary dims) */
int omreplay_height(const OmReplay *r);
int omreplay_draws (const OmReplay *r, int idx);
int omreplay_calls (const OmReplay *r, int idx);

/* Re-issue frame idx's calls and read back the secondary surface. Returns a
 * pointer to W*H*4 BGRA bytes owned by the core (valid until the next render /
 * close), or NULL on error. */
const uint8_t *omreplay_render(OmReplay *r, int idx);

void omreplay_close(OmReplay *r);

#ifdef __cplusplus
}
#endif

#endif /* OMREPLAY_CORE_H */
