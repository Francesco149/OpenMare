/*
 * Port-side call tracer — per-frame JSONL of which port functions ran,
 * counterpart of the Frida call_trace emitter in tools/frida/openmare-agent.js.
 * Together they feed tools/analyze/call_trace_diff.py, which walks both sides
 * of a (anchor-aligned) frame and reports:
 *
 *   • retail-only VAs — engine functions retail called that we never reached
 *     (= unported functions) or ported functions missing a CALL_TRACE_ENTER.
 *   • port-only VAs   — functions we called that retail didn't (= divergence).
 *   • overlap         — both sides called (candidates for I/O / state diff).
 *
 * Schema (matches the agent's call_trace event, modulo ts):
 *   {"va": <ghidra_va>, "ret_va": <module_relative>, "frame": <N>}
 *
 *   • va     — the engine Ghidra VA the port function implements, declared
 *              by the CALL_TRACE_ENTER(0x4xxxxx) probe (annotation-driven:
 *              explicit, lossless, doubles as port↔engine documentation; no
 *              false positives). ImageBase 0x00400000.
 *   • ret_va — caller PC, module-relative (PC − 0x00400000). Supplementary;
 *              the diff keys on `va`.
 *   • frame  — the port sim-frame (g_frame_counter), same numbering as the
 *              frame capture + (eventually) the d3d/sgl trace.
 *
 * Wiring (src/main.c): parse_cmdline absorbs `--call-trace <path>` (+ optional
 * `--call-trace-frames i,j,k`); call_trace_begin_frame(N) at the top of the
 * per-frame dispatch, call_trace_end_frame() after (fflush), shutdown closes.
 *
 * Cost when disabled: one load + branch on g_call_trace_on per probe.
 * See docs/plans/parity-diff-machinery.md §"Phase 1".
 */
#ifndef OPENMARE_CALL_TRACE_H
#define OPENMARE_CALL_TRACE_H

#include <stddef.h>

/* Fast gate — non-zero only between init_from_cli and shutdown AND when the
 * current frame is in the (optional) frame filter. Read inline by the macro
 * so an un-traced run pays a single branch per probe. */
extern int g_call_trace_on;

void call_trace_init_from_cli(const char *path,
                              const unsigned *frames, size_t n_frames);
void call_trace_begin_frame(unsigned frame);
void call_trace_end_frame(void);
void call_trace_shutdown(void);

/* Emit one row. ret_addr is the caller's PC (captured by the macro so it's
 * the probe site, not this function). */
void call_trace_emit(unsigned va, void *ret_addr);

/* Annotate a ported function with the engine Ghidra VA it implements. */
#define CALL_TRACE_ENTER(va)                                                 \
    do {                                                                     \
        if (g_call_trace_on)                                                 \
            call_trace_emit((unsigned)(va), __builtin_return_address(0));    \
    } while (0)

#endif /* OPENMARE_CALL_TRACE_H */
