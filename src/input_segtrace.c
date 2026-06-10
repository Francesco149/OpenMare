/*
 * input_segtrace.c — port-side anchor-gated segtrace replay. See the header.
 *
 * Pure C: no Win32, no engine. A tiny purpose-built JSONL reader handles our
 * own machine-generated format (flat objects, the fixed key set in the header);
 * it is deliberately NOT a general JSON parser — the distiller is the only
 * producer, and the host test pins the field extraction (incl. negative lparam,
 * comments, the wait/caprange ops).
 */
#include "input_segtrace.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- minimal field extraction over one JSONL line ----------------------- */

/* Position just past the `:` of a `"key":` pair (key includes its quotes, e.g.
 * "\"frame\""). Returns the value start (after whitespace), or NULL. */
static const char *field_value(const char *line, const char *key)
{
    const char *p = strstr(line, key);
    if (!p)
        return NULL;
    p += strlen(key);
    while (*p == ' ' || *p == '\t')
        p++;
    if (*p != ':')
        return NULL;
    p++;
    while (*p == ' ' || *p == '\t')
        p++;
    return p;
}

static int field_int(const char *line, const char *key, long *out)
{
    const char *p = field_value(line, key);
    if (!p)
        return 0;
    char *end;
    long v = strtol(p, &end, 10);
    if (end == p)
        return 0;
    *out = v;
    return 1;
}

static int field_str(const char *line, const char *key, char *buf, size_t cap)
{
    const char *p = field_value(line, key);
    if (!p || *p != '"')
        return 0;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < cap)
        buf[i++] = *p++;
    buf[i] = '\0';
    return 1;
}

/* "caprange":[a,b,c] → three ints. Missing trailing values default per the
 * window (count defaults via the caller; here we read what's present). */
static int field_caprange(const char *line, int32_t out[3])
{
    const char *p = field_value(line, "\"caprange\"");
    if (!p || *p != '[')
        return 0;
    p++;
    out[0] = out[1] = 0;
    out[2] = 1;
    for (int i = 0; i < 3; i++) {
        while (*p == ' ' || *p == '\t')
            p++;
        char *end;
        long v = strtol(p, &end, 10);
        if (end == p)
            break;
        out[i] = (int32_t)v;
        p = end;
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == ',')
            p++;
        else
            break;
    }
    return 1;
}

/* ---- growable builders --------------------------------------------------- */

static struct seg_segment *push_segment(struct input_segtrace *t,
                                        const char *wait)
{
    if (t->n_segs >= t->cap_segs) {
        int nc = t->cap_segs ? t->cap_segs * 2 : 4;
        struct seg_segment *ns = realloc(t->segs, (size_t)nc * sizeof *ns);
        if (!ns)
            return NULL;
        t->segs = ns;
        t->cap_segs = nc;
    }
    struct seg_segment *s = &t->segs[t->n_segs++];
    memset(s, 0, sizeof *s);
    if (wait)
        snprintf(s->wait, sizeof s->wait, "%s", wait);
    return s;
}

static int push_row(struct seg_segment *s, const struct seg_row *row)
{
    if (s->n_rows >= s->cap_rows) {
        int nc = s->cap_rows ? s->cap_rows * 2 : 8;
        struct seg_row *nr = realloc(s->rows, (size_t)nc * sizeof *nr);
        if (!nr)
            return -1;
        s->rows = nr;
        s->cap_rows = nc;
    }
    s->rows[s->n_rows++] = *row;
    return 0;
}

/* ---- parse --------------------------------------------------------------- */

int input_segtrace_parse(struct input_segtrace *out, const char *text)
{
    memset(out, 0, sizeof *out);
    /* segment 0 (no wait) is always present so pre-anchor rows have a home. */
    if (!push_segment(out, ""))
        return -1;

    const char *p = text ? text : "";
    char line[1024];
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len >= sizeof line)
            len = sizeof line - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        p = nl ? nl + 1 : p + strlen(p);

        /* trim leading space; skip blanks + `#` comments */
        const char *s = line;
        while (*s == ' ' || *s == '\t')
            s++;
        if (*s == '\0' || *s == '#')
            continue;

        char wait[SEG_WAIT_MAX];
        if (field_str(s, "\"wait\"", wait, sizeof wait)) {
            if (!push_segment(out, wait))
                goto oom;
            continue;
        }
        struct seg_segment *cur = &out->segs[out->n_segs - 1];
        int32_t cap[3];
        if (field_caprange(s, cap)) {
            cur->has_cap = 1;
            cur->cap[0] = cap[0];
            cur->cap[1] = cap[1];
            cur->cap[2] = cap[2];
            continue;
        }
        long frame, msg;
        if (field_int(s, "\"frame\"", &frame) && field_int(s, "\"msg\"", &msg)) {
            struct seg_row row;
            memset(&row, 0, sizeof row);
            row.frame = (uint32_t)(frame < 0 ? 0 : frame);
            row.msg = (int32_t)msg;
            long v;
            row.wparam = field_int(s, "\"wparam\"", &v) ? (int32_t)v : 0;
            row.lparam = field_int(s, "\"lparam\"", &v) ? (int32_t)v : 0;
            int hx = field_int(s, "\"pt_x\"", &v);
            row.x = hx ? (int32_t)v : 0;
            int hy = field_int(s, "\"pt_y\"", &v);
            row.y = hy ? (int32_t)v : 0;
            row.has_pt = hx && hy;
            if (push_row(cur, &row) != 0)
                goto oom;
        }
        /* anything else (rngseed/esc/unknown) is silently skipped */
    }
    return 0;

oom:
    input_segtrace_free(out);
    return -1;
}

int input_segtrace_load(struct input_segtrace *out, const char *path)
{
    memset(out, 0, sizeof *out);
    FILE *fp = fopen(path, "rb");
    if (!fp)
        return -1;
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return -1;
    }
    long sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return -1;
    }
    rewind(fp);
    char *buf = malloc((size_t)sz + 1);
    if (!buf) {
        fclose(fp);
        return -1;
    }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[got] = '\0';
    int rc = input_segtrace_parse(out, buf);
    free(buf);
    return rc;
}

void input_segtrace_free(struct input_segtrace *t)
{
    if (!t)
        return;
    for (int i = 0; i < t->n_segs; i++)
        free(t->segs[i].rows);
    free(t->segs);
    memset(t, 0, sizeof *t);
}

/* ---- replay state machine ------------------------------------------------ */

void input_replay_init(struct input_replay *rs, const struct input_segtrace *t)
{
    rs->t = t;
    rs->seg_i = 0;
    rs->row_i = 0;
    rs->base = 0;
}

/* Dispatch the current segment's rows whose absolute frame is <= `upto`. */
static void drain(struct input_replay *rs, uint32_t upto,
                  seg_dispatch_fn dispatch, void *user)
{
    if (rs->seg_i >= rs->t->n_segs)
        return;
    const struct seg_segment *seg = &rs->t->segs[rs->seg_i];
    while (rs->row_i < seg->n_rows) {
        uint32_t abs = rs->base + seg->rows[rs->row_i].frame;
        if (abs > upto)
            break;
        if (dispatch)
            dispatch(&seg->rows[rs->row_i], user);
        rs->row_i++;
    }
}

void input_replay_on_anchor(struct input_replay *rs, const char *name,
                            uint32_t frame, seg_dispatch_fn dispatch,
                            void *user)
{
    if (rs->seg_i + 1 >= rs->t->n_segs)
        return;                                  /* no pending segment */
    const struct seg_segment *next = &rs->t->segs[rs->seg_i + 1];
    if (strcmp(next->wait, name) != 0)
        return;                                  /* not the awaited anchor */

    /* Flush any straggler rows of the current segment (all due by now — the
     * distiller buckets a row into the segment BEFORE the next anchor), then
     * open the next segment based at the firing frame. */
    drain(rs, UINT32_MAX, dispatch, user);
    rs->seg_i++;
    rs->row_i = 0;
    rs->base = frame;
}

void input_replay_tick(struct input_replay *rs, uint32_t frame,
                       seg_dispatch_fn dispatch, void *user)
{
    drain(rs, frame, dispatch, user);
}

int input_replay_done(const struct input_replay *rs)
{
    /* Done only when we're on the LAST segment and its rows are exhausted; a
     * trace still parked before an un-fired wait has more to do. */
    if (rs->seg_i + 1 < rs->t->n_segs)
        return 0;
    if (rs->seg_i >= rs->t->n_segs)
        return 1;
    return rs->row_i >= rs->t->segs[rs->seg_i].n_rows;
}
