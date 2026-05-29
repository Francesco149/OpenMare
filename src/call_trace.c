/* Port-side call tracer. See call_trace.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "call_trace.h"

#define IMAGE_BASE 0x00400000u
#define MAX_FRAMES_FILTER 64

int g_call_trace_on = 0;          /* gate read by the CALL_TRACE_ENTER macro */

static FILE     *g_ct_file        = NULL;
static unsigned  g_ct_frame       = 0;
static int       g_ct_active      = 0;   /* file open (independent of frame gate) */
static unsigned  g_ct_frames[MAX_FRAMES_FILTER];
static size_t    g_ct_n_frames    = 0;   /* 0 = every frame */

void call_trace_init_from_cli(const char *path,
                              const unsigned *frames, size_t n_frames)
{
    if (!path) return;
    g_ct_file = fopen(path, "wb");
    if (!g_ct_file) {
        fprintf(stderr, "[call_trace] fopen(\"%s\") failed\n", path);
        return;
    }
    g_ct_n_frames = (n_frames > MAX_FRAMES_FILTER) ? MAX_FRAMES_FILTER : n_frames;
    if (frames && g_ct_n_frames)
        memcpy(g_ct_frames, frames, g_ct_n_frames * sizeof(unsigned));
    g_ct_active = 1;
    fprintf(stderr, "[call_trace] writing %s (%s)\n", path,
            g_ct_n_frames ? "frame-filtered" : "every frame");
}

static int frame_in_filter(unsigned f)
{
    if (g_ct_n_frames == 0) return 1;
    for (size_t i = 0; i < g_ct_n_frames; i++)
        if (g_ct_frames[i] == f) return 1;
    return 0;
}

void call_trace_begin_frame(unsigned frame)
{
    g_ct_frame = frame;
    /* The macro gate combines "file open" with "this frame is wanted" so the
     * hot probe path is a single branch. */
    g_call_trace_on = (g_ct_active && frame_in_filter(frame));
}

void call_trace_emit(unsigned va, void *ret_addr)
{
    if (!g_ct_file) return;
    unsigned ret_rel = (unsigned)((uintptr_t)ret_addr) - IMAGE_BASE;
    fprintf(g_ct_file, "{\"va\": %u, \"ret_va\": %u, \"frame\": %u}\n",
            va, ret_rel, g_ct_frame);
}

void call_trace_end_frame(void)
{
    if (g_ct_file) fflush(g_ct_file);
}

void call_trace_shutdown(void)
{
    g_call_trace_on = 0;
    g_ct_active = 0;
    if (g_ct_file) { fclose(g_ct_file); g_ct_file = NULL; }
}
