# Engine quirks

A running collection of small things the original Patrician 3 engine does
that are weird, charming, or inexplicable. Each entry is short — one
paragraph or two, optional code snippet, source pointer.

> See `docs/AGENT-WORKFLOW.md` for the convention. Add an entry whenever
> something makes you blink at the decompiler output. Bias toward
> recording it before you forget *why* it surprised you.

---

## 1. CPR archive index pages are 4 KB-aligned

Every `Chunk` in a CPR archive has `index_size == 0x1000` (4 KB) even
when only one IndexEntry is present. The slack between the actual entry
data and the page boundary is zero-padding. A second u32 in the chunk
header (`used_bytes`) records the actual number of header + entry bytes
used; the reference cprcli parser ignores this field entirely.

Most likely cause: the engine's archive loader reads index pages in one
I/O — 4 KB matches the standard Windows page size, so the engine probably
either memory-maps each index page or issues a single
`ReadFile(handle, buf, 4096, …)` per chunk. The padding is the cost of
keeping that read path simple.

> 📍 See `docs/findings/cpr-archives.md` §Layout for the full format.
> Parser: `tools/extract/cpr.py`.
