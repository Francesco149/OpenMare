/*
 * SGL renderer — dispatch state.
 *
 * The global at DAT_0506e960 is an instance of this class.  Holds the
 * "currently active" source and destination surfaces that every 2D
 * draw / blit op dispatches through.
 *
 * Discovered while hunting where DAT_0506e984 (= DAT_0506e960 + 0x24)
 * gets set — r2 reported 41 reads + 0 writes against DAT_0506e984
 * because Ghidra recognized the writes as `this+0x24` stores inside
 * FUN_0501dbf0 (now sgl_dispatch::set_dest).  See
 * docs/findings/ddraw-dll.md.
 *
 * Field offsets:
 *   +0x00..+0x0b  unknown
 *   +0x0c  list-node base (used by FUN_0501c2a0 — intrusive list mgmt)
 *   +0x10..+0x14  per-renderer prev/next pointers (managed by FUN_0501c2a0)
 *   +0x18..+0x1c  unknown
 *   +0x20  active_source  ← DAT_0506e980
 *   +0x24  active_dest    ← DAT_0506e984 — the elusive global
 *   +0x28..+0x2b  unknown
 *
 * Size is currently unbounded; we only know the structure up to +0x28.
 * Pad to 0x40 to cover the next page of expected fields without
 * over-committing.
 *
 * Tagging note: see docs/findings/cpp-recovery-workflow.md "Header
 * authoring rules" — no preprocessor directives, literal array sizes.
 */

struct sgl_dispatch {
    unsigned char  pad_00_0c[12];   /* +0x00..+0x0b — unknown */
    void          *list_node;       /* +0x0c — list head used by linked-list mgmt */
    void          *prev;            /* +0x10 — intrusive prev */
    void          *next;            /* +0x14 — intrusive next */
    unsigned char  pad_18_20[8];    /* +0x18..+0x1f — unknown */
    void          *active_source;   /* +0x20 — current source surface */
    void          *active_dest;     /* +0x24 — current dest surface */
    unsigned char  pad_28_40[24];   /* +0x28..+0x3f — unknown */
};
